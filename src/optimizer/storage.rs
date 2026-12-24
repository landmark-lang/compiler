//! Storage private to one evaluation. Indices are stable through vector growth
//! and never become host addresses. Tombstones prevent reuse after a move.

use super::*;

pub(super) struct Cell {
    pub value: Option<Constant>,
    pub ty: String,
    writable: bool,
    owned: bool,
    locks: usize,
}

impl Constant {
    /// Recurse into aggregates before any value crosses the staging boundary.
    pub(super) fn portable(&self) -> Res<()> {
        match self {
            Self::Location(_) | Self::Pointer(..) => {
                Err("Compile-time reference cannot escape into runtime storage".into())
            }
            Self::Array(v) | Self::Tuple(v) | Self::Variant { fields: v, .. } => {
                v.iter().try_for_each(Self::portable)
            }
            Self::Record { fields, .. } => fields.values().try_for_each(Self::portable),
            _ => Ok(()),
        }
    }
}

impl Eval<'_> {
    /// An address-taken local and every copy of its reference share one cell.
    /// Only boxes can be deleted, moved or pinned by user code.
    pub(super) fn allocate(
        &mut self,
        value: Constant,
        ty: String,
        writable: bool,
        owned: bool,
    ) -> Res<usize> {
        if matches!(value, Constant::Pointer(..)) || ty == "ByteArray" {
            return Err("Reference type violates Ref constraint".into());
        }
        check(&value, &ty)?;
        let index = self.cells.len();
        self.cells.push(Cell {
            value: Some(value.at_width(&ty)?),
            ty,
            writable,
            owned,
            locks: 0,
        });
        Ok(index)
    }

    pub(super) fn read(&self, value: &Constant) -> Res<Constant> {
        if let Constant::Location(i) = value {
            self.cells[*i]
                .value
                .clone()
                .ok_or_else(|| "Invalid compile-time address".into())
        } else {
            Ok(value.clone())
        }
    }

    pub(super) fn borrow(&mut self, env: &mut Env, id: NodeId) -> Res<usize> {
        let n = self.node(id);
        let (value, mutable, ty) = env
            .get_mut(&n.id)
            .filter(|_| n.as_identifier().is_some())
            .ok_or("ref requires an addressable compile-time binding")?;
        if let Constant::Location(i) = value {
            return Ok(*i);
        }
        if ty.is_empty() {
            *ty = value.name();
        }
        let index = self.allocate(value.clone(), ty.clone(), *mutable, false)?;
        *value = Constant::Location(index);
        Ok(index)
    }

    fn store(&mut self, i: usize, value: Constant) -> Res<()> {
        let cell = &mut self.cells[i];
        if !cell.writable || cell.locks != 0 || cell.value.is_none() {
            return Err("Invalid compile-time reference write".into());
        }
        check(&value, &cell.ty)?;
        cell.value = Some(value.at_width(&cell.ty)?);
        Ok(())
    }

    /// Write through a nested field or subscript by rebuilding its owner.
    /// The outermost binding supplies the mutation permission.
    pub(super) fn assign(&mut self, env: &mut Env, id: NodeId, value: Constant) -> Res<()> {
        let node = self.node(id);
        if let Some(r) = node.as_property_reference() {
            let head = r.head.ok_or("Invalid field target")?;
            let field = &self.node(r.value.ok_or("Missing field")?).id;
            let mut object = self.expression(env, head)?;
            let slot = match &mut object {
                Constant::Record { fields, .. } => fields.get_mut(field),
                Constant::Tuple(v) => field.parse::<usize>().ok().and_then(|i| v.get_mut(i)),
                _ => None,
            }
            .ok_or("Invalid compile-time field")?;
            check(&value, &slot.name())?;
            *slot = value;
            return self.assign(env, head, object);
        }
        if let Some(e) = node
            .as_expression()
            .filter(|e| e.operator == Some(SubscriptGet))
        {
            let head = e.left.ok_or("Missing array")?;
            let mut array = self.expression(env, head)?;
            let Constant::Array(items) = &mut array else {
                return Err("Expected array".into());
            };
            let index = e.right.ok_or("Missing index")?;
            if !pure_expression(self.a, index) {
                return Err("Index with effects is unsupported in compile-time assignment".into());
            }
            let i = self.expression(env, index)?.index()?;
            let slot = items
                .get_mut(i)
                .ok_or("Compile-time array index out of bounds")?;
            check(&value, &slot.name())?;
            *slot = value;
            return self.assign(env, head, array);
        }
        let (old, writable, ty) = env.get_mut(&node.id).ok_or("Invalid comptime assignment")?;
        if !*writable {
            return Err("Cannot modify a constant or runtime binding".into());
        }
        if let Constant::Location(i) = old {
            return self.store(*i, value);
        }
        if !ty.is_empty() {
            check(&value, ty)?;
        }
        *old = value.at_width(ty)?;
        Ok(())
    }

    /// Interpret the same reference operations exposed by std:lmk/memory.
    pub(super) fn pointer_call(
        &mut self,
        slot: Option<usize>,
        ty: &str,
        name: &str,
        args: &[Constant],
    ) -> Res<Constant> {
        let live = slot.is_some_and(|i| self.cells[i].value.is_some());
        match (name, args) {
            ("isNull", []) => return Ok(Constant::Bool(slot.is_none())),
            ("isValid", []) => return Ok(Constant::Bool(live)),
            ("deref", []) => {
                let payload = slot.and_then(|i| self.cells[i].value.clone());
                return self.variant(
                    "Option",
                    vec![ty.into()],
                    if live { "Some" } else { "None" },
                    payload.into_iter().collect(),
                );
            }
            ("delete", []) if slot.is_none() => return Ok(Constant::Unit),
            _ => (),
        }
        let index = slot
            .filter(|_| live)
            .ok_or("Invalid compile-time reference")?;
        if let ("set", [v]) = (name, args) {
            self.store(index, v.clone())?;
            return Ok(Constant::Unit);
        }
        let cell = &mut self.cells[index];
        if !cell.owned {
            return Err("Expected an owned compile-time reference".into());
        }
        match (name, args) {
            ("lock", []) => cell.locks += 1,
            ("unlock", []) if cell.locks != 0 => cell.locks -= 1,
            ("move" | "delete", []) if cell.locks == 0 => {
                let value = cell.value.take().unwrap();
                if name == "move" {
                    let i = self.allocate(value, ty.into(), true, true)?;
                    return Ok(Constant::Pointer(Some(i), ty.into()));
                }
            }
            _ => return Err(format!("Invalid compile-time reference operation {name}")),
        }
        Ok(Constant::Unit)
    }
}

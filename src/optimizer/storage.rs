//! Storage private to one evaluation. Indices are stable through vector growth
//! and never become host addresses. Tombstones prevent reuse after a move.

use super::*;

pub(super) struct Cell {
    pub arena: usize,
    pub value: Option<Constant>,
    pub ty: String,
    pub(super) writable: bool,
    parent: Option<(usize, Projection)>,
    owned: bool,
    locks: usize,
}

/// A path segment retains identity across updates to a containing record.
enum Projection {
    Field(String),
    Element(usize),
}
impl Projection {
    fn slot<'a>(&self, object: &'a Constant) -> Option<&'a Constant> {
        match (self, object) {
            (Self::Field(name), Constant::Record { fields, .. }) => fields.get(name),
            (Self::Element(index), Constant::Tuple(v)) => v.get(*index),
            _ => None,
        }
    }
    fn slot_mut<'a>(&self, object: &'a mut Constant) -> Option<&'a mut Constant> {
        match (self, object) {
            (Self::Field(name), Constant::Record { fields, .. }) => fields.get_mut(name),
            (Self::Element(index), Constant::Tuple(v)) => v.get_mut(*index),
            _ => None,
        }
    }
}

impl Constant {
    /// Recurse into aggregates before any value crosses the staging boundary.
    pub(super) fn portable(&self) -> Res<()> {
        match self {
            Self::Address(_) | Self::Context(_) | Self::Location(_) | Self::Pointer(Some(_), _) => {
                Err("Compile-time reference cannot escape into runtime storage".into())
            }
            Self::Array(v, _) | Self::Tuple(v) | Self::Variant { fields: v, .. } => {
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
        self.semantics()
            .owner(&Ty::of("Ref", Ty::from_label(&ty)))?;
        self.charge_storage(1)?;
        check(&value, &ty)?;
        let index = self.cells.len();
        self.cells.push(Cell {
            arena: self.regions.frame.destination,
            value: Some(value.at_width(&ty)?),
            ty,
            writable,
            owned,
            parent: None,
            locks: 0,
        });
        Ok(index)
    }

    /// Read a projection through its parent on every access. A reference to
    /// a field must observe replacement of the whole record, and a later
    /// field write must preserve changes to siblings made by the RHS.
    pub(super) fn read(&self, value: &Constant) -> Res<Constant> {
        let Constant::Location(index) = value else {
            return Ok(value.clone());
        };
        let cell = &self.cells[*index];
        if let Some((parent, field)) = &cell.parent {
            let base = self.read(&Constant::Location(*parent))?;
            return field
                .slot(&base)
                .cloned()
                .ok_or_else(|| "Invalid compile-time field".into());
        }
        cell.value
            .clone()
            .ok_or_else(|| "Invalid compile-time address".into())
    }

    /// Only identifiers, tuple elements and record fields can be borrowed.
    /// Indexed access is a getter, so updates use a getter/setter pair.
    pub(super) fn addressable(&self, env: &Env, id: NodeId) -> bool {
        let n = self.node(id);
        n.as_identifier().is_some() && env.contains_key(&n.id)
            || n.as_property_reference().is_some_and(|r| {
                !r.is_static
                    && r.value
                        .is_some_and(|v| self.node(v).as_function_call().is_none())
                    && r.head.is_some_and(|head| self.addressable(env, head))
            })
    }

    pub(super) fn location(&mut self, env: &mut Env, id: NodeId) -> Res<usize> {
        let n = self.node(id);
        if let Some(r) = n.as_property_reference().filter(|r| !r.is_static) {
            let parent = self.location(env, r.head.ok_or("Missing field owner")?)?;
            let object = self.read(&Constant::Location(parent))?;
            let member = &self.node(r.value.ok_or("Missing field name")?).id;
            let (key, assignable) = match &object {
                Constant::Record { owner, .. } => (
                    Projection::Field(member.clone()),
                    self.symbols
                        .field_access(self.a, &self.access, owner, member)?,
                ),
                Constant::Tuple(_) => (
                    Projection::Element(member.parse().map_err(|_| "Invalid tuple index")?),
                    true,
                ),
                _ => return Err("Expected a record or tuple".into()),
            };
            let ty = key
                .slot(&object)
                .ok_or("Invalid compile-time field")?
                .label();
            let index = self.cells.len();
            self.cells.push(Cell {
                arena: self.cells[parent].arena,
                value: None,
                ty,
                writable: assignable && self.cells[parent].writable,
                owned: false,
                locks: 0,
                parent: Some((parent, key)),
            });
            return Ok(index);
        }
        let (value, mutable, ty) = env
            .get_mut(&n.id)
            .filter(|_| n.as_identifier().is_some())
            .ok_or("ref requires an addressable compile-time binding")?;
        if let Constant::Location(i) = value {
            return Ok(*i);
        }
        if ty.is_empty() {
            *ty = value.label();
        }
        let index = self.cells.len();
        self.cells.push(Cell {
            arena: if n.id == "this" {
                self.regions
                    .frame
                    .receiver
                    .unwrap_or(self.regions.frame.destination)
            } else {
                self.regions.frame.destination
            },
            value: Some(value.clone()),
            ty: ty.clone(),
            writable: *mutable,
            owned: false,
            locks: 0,
            parent: None,
        });
        *value = Constant::Location(index);
        Ok(index)
    }

    pub(super) fn borrow(&mut self, env: &mut Env, id: NodeId) -> Res<usize> {
        let index = self.location(env, id)?;
        let ty = Ty::of("Ref", Ty::from_label(&self.cells[index].ty));
        self.semantics().owner(&ty)?;
        if self.cells[index].parent.is_some() && !self.cells[index].writable {
            return Err("Cannot borrow a final field for writing".into());
        }
        Ok(index)
    }

    pub(super) fn store(&mut self, index: usize, value: Constant) -> Res<()> {
        let cell = &self.cells[index];
        if !cell.writable || cell.locks != 0 {
            return Err(if cell.parent.is_some() {
                "Cannot modify final field".into()
            } else {
                "Invalid compile-time reference write. Cannot modify a constant or runtime binding"
                    .into()
            });
        }
        let value = value.convert_to(&cell.ty)?;
        if let Some((parent, key)) = &cell.parent {
            let mut object = self.read(&Constant::Location(*parent))?;
            *key.slot_mut(&mut object)
                .ok_or("Invalid compile-time field")? = value;
            self.store(*parent, object)
        } else {
            if cell.value.is_none() {
                return Err("Invalid compile-time reference write".into());
            }
            self.keep_value(cell.arena, &value);
            self.cells[index].value = Some(value);
            Ok(())
        }
    }

    /// Interpret the same reference operations exposed by std:lmk/memory.
    pub(super) fn pointer_call(
        &mut self,
        slot: Option<usize>,
        ty: &str,
        name: &str,
        args: &[Constant],
    ) -> Res<Constant> {
        let current = slot.and_then(|i| self.read(&Constant::Location(i)).ok());
        let live = current.is_some();
        match (name, args) {
            ("unwrap", []) => return Ok(Constant::Address(slot)),
            ("isNull", []) => return Ok(Constant::Bool(slot.is_none())),
            ("isValid", []) => return Ok(Constant::Bool(live)),
            ("deref", []) => {
                self.semantics()
                    .require_copyable(&Ty::from_label(ty), "Ref.deref")?;
                let payload = current;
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
            if let Some(value) = current {
                self.dispose(value)?;
            }
            self.store(index, v.clone())?;
            return Ok(Constant::Unit);
        }
        let cell = &mut self.cells[index];
        if !cell.owned {
            return Err("Expected an owned compile-time reference".into());
        }
        match (name, args) {
            ("lock", []) => {
                cell.locks += 1;
                self.regions.pin(cell.arena);
            }
            ("unlock", []) if cell.locks != 0 => {
                cell.locks -= 1;
                let arena = cell.arena;
                self.regions.unpin(arena);
                self.release_arena(arena)?;
            }
            ("move", [Constant::Context(_)]) | ("delete", []) if cell.locks == 0 => {
                let value = cell.value.take().unwrap();
                if let [Constant::Context(arena)] = args {
                    let i = self.boxed(*arena, value, ty.into())?;
                    return Ok(Constant::Pointer(Some(i), ty.into()));
                }
                self.dispose(value)?;
            }
            _ => return Err(format!("Invalid compile-time reference operation {name}")),
        }
        Ok(Constant::Unit)
    }
}

impl Eval<'_> {
    /// Unlike a user-visible box, a capture cell may contain a reference.
    /// No pointer to the host's allocation is ever visible to Landmark.
    pub(super) fn snapshot(&mut self, value: Constant, writable: bool) -> Res<usize> {
        self.charge_storage(1)?;
        let index = self.cells.len();
        self.cells.push(Cell {
            arena: self.regions.frame.destination,
            ty: value.label(),
            value: Some(value),
            writable,
            owned: false,
            locks: 0,
            parent: None,
        });
        Ok(index)
    }
}

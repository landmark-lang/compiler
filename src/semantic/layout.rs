//! Layout of the native Landmark ABI. The driver builds for the host, so a
//! pointer and size_t have the host word width. Generated C checks every size
//! and alignment with static assertions before a program can be linked.
use super::*;
use std::{
    cell::RefCell,
    collections::HashMap,
    mem::{align_of, size_of},
};

/// The first 32 identifiers belong to the runtime. Type queries can reserve
/// identifiers during staging, before the backend emits that type's layout.
/// A package has its own table, independent of earlier compiler invocations.
#[derive(Default)]
pub struct TypeRegistry(RefCell<BTreeMap<Ty, usize>>);
impl TypeRegistry {
    pub fn id(&self, ty: &Ty) -> usize {
        if ty.is("void") || ty.is("Never") {
            return 0;
        }
        let mut codes = self.0.borrow_mut();
        let next = codes.len() + 32;
        *codes.entry(ty.clone()).or_insert(next)
    }
    pub fn variant(&self, ty: &Ty, name: &str) -> usize {
        self.id(&Ty::of(&format!("$variant:{name}"), ty.clone()))
    }
    pub fn capacity(&self) -> usize {
        self.0.borrow().len() + 32
    }
    pub fn lookup(&self, id: usize) -> Option<Ty> {
        self.0
            .borrow()
            .iter()
            .find(|(_, v)| **v == id)
            .map(|(k, _)| k.clone())
    }
    pub fn types(&self) -> Vec<Ty> {
        self.0
            .borrow()
            .keys()
            .filter(|t| !t.0.starts_with("$variant:"))
            .cloned()
            .collect()
    }
}

/// Offsets are in declaration order. Enum offsets describe the tag and the
/// union, whose alignment is the maximum over all variant payloads.
#[derive(Clone, Debug)]
pub struct Layout {
    pub size: usize,
    pub align: usize,
    pub offsets: Vec<usize>,
}
impl Layout {
    fn scalar<T>() -> Self {
        Self {
            size: size_of::<T>(),
            align: align_of::<T>(),
            offsets: vec![],
        }
    }
    fn padded(size: usize, alignment: usize) -> Res<usize> {
        size.checked_add(alignment - 1)
            .map(|v| v & !(alignment - 1))
            .ok_or_else(|| "Type is too large for the target".into())
    }
    pub(super) fn record(fields: impl IntoIterator<Item = Self>) -> Res<Self> {
        let mut result = Self::scalar::<()>();
        for field in fields {
            let offset = Self::padded(result.size, field.align)?;
            result.offsets.push(offset);
            result.size = offset
                .checked_add(field.size)
                .ok_or("Record size overflows size_t")?;
            result.align = result.align.max(field.align);
        }
        result.size = Self::padded(result.size.max(1), result.align)?;
        Ok(result)
    }
}

impl Semantics<'_> {
    pub fn is_enum(&self, t: &Ty) -> bool {
        self.symbols
            .types
            .get(&t.0)
            .is_some_and(|&id| self.node(id).as_enum().is_some())
    }

    /// Resolve every member against the owning instantiation, preserving
    /// declaration order even when a literal lists fields in another order.
    pub fn fields(&self, t: &Ty) -> Res<Vec<(String, Ty)>> {
        if t.is("tuple") {
            return Ok(t
                .1
                .iter()
                .enumerate()
                .map(|(i, v)| (i.to_string(), v.clone()))
                .collect());
        }
        let Some(c) = self
            .symbols
            .types
            .get(&t.0)
            .and_then(|&id| self.node(id).as_class())
        else {
            return Ok(vec![]);
        };
        let sub = self.owner(t)?;
        c.children
            .children
            .iter()
            .filter_map(|&id| {
                let n = self.node(id);
                let v = n.as_variable()?;
                Some(
                    self.ty(v.data_type.as_ref()?, &sub)
                        .map(|ty| (n.id.clone(), ty)),
                )
            })
            .collect()
    }

    /// The position of a variant is its tag in both the interpreter and C.
    pub fn variants(&self, t: &Ty) -> Res<Vec<(String, Vec<Ty>)>> {
        let sub = self.owner(t)?;
        let en = self
            .symbols
            .types
            .get(&t.0)
            .and_then(|&id| self.node(id).as_enum())
            .ok_or("Expected an enum")?;
        en.children
            .children
            .iter()
            .filter_map(|&id| {
                let n = self.node(id);
                let v = n.as_enum_variant()?;
                Some(
                    v.parameters
                        .iter()
                        .map(|p| self.ty(p, &sub))
                        .collect::<Res<Vec<_>>>()
                        .map(|types| (n.id.clone(), types)),
                )
            })
            .collect()
    }

    pub fn layout(&self, t: &Ty) -> Res<Layout> {
        self.layout_inner(t, &mut HashMap::new(), 0)
    }

    /// In-progress entries detect direct and mutual by-value cycles. Pointer,
    /// array, task and callable representations do not recurse through targets.
    fn layout_inner(
        &self,
        t: &Ty,
        cache: &mut HashMap<Ty, Option<Layout>>,
        depth: usize,
    ) -> Res<Layout> {
        if depth > 96 {
            return Err("Unbounded generic type expansion".into());
        }
        if let Some(value) = cache.get(t) {
            return value.clone().ok_or_else(|| {
                format!(
                    "Recursive by-value layout for {}. Use Ref for an indirect field",
                    t.label()
                )
            });
        }
        cache.insert(t.clone(), None);
        let layout = match t.0.as_str() {
            "void" | "Never" => return Err(format!("{} has no value layout", t.label())),
            "boolean" | "byte" | "Unit" => Layout::scalar::<u8>(),
            "int16" | "uint16" => Layout::scalar::<u16>(),
            "int32" | "uint32" | "float32" => Layout::scalar::<u32>(),
            "int" | "int64" | "uint" | "uint64" | "float64" => Layout::scalar::<u64>(),
            "int128" | "uint128" => Layout::scalar::<u128>(),
            "string" | "Array" | "Environment" => Layout::scalar::<[usize; 3]>(),
            "fn" => Layout::scalar::<[usize; 2]>(),
            "Context" | "Ref" | "Task" | "any" | "ByteArray" => Layout::scalar::<usize>(),
            name if crate::optimizer::io_object(name) => Layout::scalar::<usize>(),
            _ if self.is_enum(t) => {
                let mut payload = Layout::scalar::<u8>();
                let variants = self.variants(t)?;
                if variants.is_empty() {
                    return Err(format!("{} has no variants", t.label()));
                }
                for (_, params) in variants {
                    let mut parts = vec![Layout::scalar::<u8>()];
                    for p in params {
                        parts.push(self.layout_inner(&p, cache, depth + 1)?);
                    }
                    let variant = Layout::record(parts)?;
                    payload.size = payload.size.max(variant.size);
                    payload.align = payload.align.max(variant.align);
                }
                payload.size = Layout::padded(payload.size, payload.align)?;
                Layout::record([Layout::scalar::<u32>(), payload])?
            }
            _ => {
                let mut fields = vec![];
                for (_, ty) in self.fields(t)? {
                    fields.push(self.layout_inner(&ty, cache, depth + 1)?);
                }
                Layout::record(fields)?
            }
        };
        cache.insert(t.clone(), Some(layout.clone()));
        Ok(layout)
    }
}

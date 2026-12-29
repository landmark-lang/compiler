//! Build the same inspectable value for static queries, staged type
//! iteration and dynamic ID lookup. The runtime never calls through an
//! erased method pointer whose ABI may differ from the declaration.
use super::*;
use crate::optimizer::Constant::{self, *};

fn record(name: &str, fields: impl IntoIterator<Item = (&'static str, Constant)>) -> Constant {
    Record {
        owner: name.into(),
        types: vec![],
        fields: fields.into_iter().map(|(k, v)| (k.into(), v)).collect(),
    }
}
fn strings(names: impl IntoIterator<Item = String>) -> Constant {
    Array(names.into_iter().map(Str).collect(), Ty::simple("string"))
}
fn attributes(n: Option<&AstNode>) -> Constant {
    Array(
        n.into_iter()
            .flat_map(|d| &d.attributes)
            .map(|(key, value)| {
                record(
                    "TypeAttribute",
                    [("name", Str(key.clone())), ("value", Str(value.clone()))],
                )
            })
            .collect(),
        Ty::simple("TypeAttribute"),
    )
}
fn visibility(n: Option<&AstNode>) -> Constant {
    let scope = n.map_or(0, |n| n.scope);
    let member = if scope & SCOPE_EXCLUSIVE != 0 {
        "exclusive"
    } else if scope & SCOPE_CLASSIFIED != 0 {
        "classified"
    } else {
        "public"
    };
    let boundary = if scope & SCOPE_INTERNAL != 0 {
        "internal"
    } else if scope & SCOPE_LIBRARY != 0 {
        "__library__"
    } else {
        return Str(member.into());
    };
    Str(if member == "public" {
        boundary.into()
    } else {
        format!("{boundary} {member}")
    })
}
impl Ty {
    fn replace_variables(&self, sub: &Sub) -> Ty {
        sub.get(&self.0).cloned().unwrap_or_else(|| {
            Ty(
                self.0.clone(),
                self.1.iter().map(|t| t.replace_variables(sub)).collect(),
            )
        })
    }
}
impl Semantics<'_> {
    pub fn methods(&self, t: &Ty) -> Vec<NodeId> {
        let mut methods = self
            .symbols
            .functions
            .iter()
            .filter(|((owner, _), _)| owner == &t.0)
            .flat_map(|(_, ids)| ids)
            .copied()
            .filter(|&id| self.symbols.applicable(id, t))
            .collect::<Vec<_>>();
        methods.sort_unstable();
        methods
    }

    fn generic_names(&self, n: &AstNode) -> Vec<String> {
        parameters(n)
            .iter()
            .map(|p| self.node(p.type_data.unwrap()).id.clone())
            .collect()
    }

    fn method_info(&self, t: &Ty, id: NodeId) -> Res<Constant> {
        let n = self.node(id);
        let f = n.as_function().unwrap();
        let mut sub = self.owner(t)?;
        let names = self.generic_names(n);
        for name in &names {
            sub.insert(name.clone(), Ty::simple(name));
        }
        let receiver = f
            .params
            .first()
            .map(|&id| self.node(id))
            .filter(|p| p.id == "this");
        let mut params = vec![];
        for &pid in f.params.iter().skip(usize::from(receiver.is_some())) {
            let p = self.node(pid);
            let d = p
                .as_variable()
                .and_then(|v| v.data_type.as_ref())
                .ok_or("Missing reflected method parameter")?;
            let ty = self.pattern(d, &sub)?;
            params.push(if p.flags & FLAG_REFERENCE != 0 {
                Ty::of("Ref", ty).label()
            } else {
                ty.label()
            });
        }
        let result = self.pattern(f.return_type.as_ref().unwrap(), &sub)?;
        let op = crate::resolver::symbols::attr(n, "operator")
            .or_else(|| self.symbols.operator_of(id))
            .unwrap_or("");
        Ok(record(
            "TypeMethod",
            [
                ("name", Str(n.id.clone())),
                ("visibility", visibility(Some(n))),
                ("hasReceiver", Bool(receiver.is_some())),
                (
                    "mutates",
                    Bool(receiver.is_some_and(|p| p.flags & FLAG_MUTABLE != 0)),
                ),
                ("parameters", strings(params)),
                ("generics", strings(names)),
                ("result", Str(result.label())),
                ("symbol", Str(op.into())),
                ("attributes", attributes(Some(n))),
            ],
        ))
    }

    pub fn describe(&self, t: &Ty) -> Res<Constant> {
        let registry = &self.symbols.registry;
        let id = registry.id(t);
        // Variant IDs refer to the payload struct, including its one-byte
        // ABI marker. The tag and enclosing union belong to the parent enum.
        if let Some(name) = t.0.strip_prefix("$variant:") {
            let parent = &t.1[0];
            let params = self
                .variants(parent)?
                .into_iter()
                .find(|(key, _)| key == name)
                .ok_or("Unknown reflected variant")?
                .1;
            let mut parts = vec![self.layout(&Ty::simple("byte"))?];
            for p in &params {
                parts.push(self.layout(p)?);
            }
            let layout = layout::Layout::record(parts)?;
            let decl = self
                .node(self.symbols.types[&parent.0])
                .as_enum()
                .unwrap()
                .children
                .children
                .iter()
                .map(|&id| self.node(id))
                .find(|n| n.id == name);
            return Ok(record(
                "TypeInfo",
                [
                    ("name", Str(format!("{}::{name}", parent.label()))),
                    ("id", Int(id as i64)),
                    ("size", Int(layout.size as i64)),
                    ("alignment", Int(layout.align as i64)),
                    ("visibility", visibility(decl)),
                    ("attributes", attributes(decl)),
                    ("generics", strings([])),
                    ("arguments", strings(params.iter().map(Ty::label))),
                    ("bases", strings([])),
                    ("fields", Array(vec![], Ty::simple("TypeField"))),
                    ("variants", Array(vec![], Ty::simple("TypeVariant"))),
                    ("methods", Array(vec![], Ty::simple("TypeMethod"))),
                ],
            ));
        }
        let decl = self.symbols.types.get(&t.0).map(|&id| self.node(id));
        let layout = self.layout(t)?;
        let mut fields = vec![];
        for (index, (name, ty)) in self.fields(t)?.into_iter().enumerate() {
            let field = decl.and_then(AstNode::as_class).and_then(|c| {
                c.children
                    .children
                    .iter()
                    .map(|&i| self.node(i))
                    .find(|v| v.id == name && v.as_variable().is_some())
            });
            fields.push(record(
                "TypeField",
                [
                    ("name", Str(name)),
                    ("typeName", Str(ty.label())),
                    ("visibility", visibility(field)),
                    (
                        "writable",
                        Bool(field.is_none_or(|v| v.flags & FLAG_FINAL == 0)),
                    ),
                    ("size", Int(self.layout(&ty)?.size as i64)),
                    (
                        "offset",
                        Int(*layout.offsets.get(index).ok_or("Missing field offset")? as i64),
                    ),
                    ("attributes", attributes(field)),
                ],
            ));
        }
        let mut variants = vec![];
        if let Some(en) = decl.and_then(AstNode::as_enum) {
            let items = en
                .children
                .children
                .iter()
                .map(|&i| self.node(i))
                .filter(|n| n.as_enum_variant().is_some());
            for (tag, ((name, params), n)) in self.variants(t)?.into_iter().zip(items).enumerate() {
                let variant = registry.variant(t, &name);
                variants.push(record(
                    "TypeVariant",
                    [
                        ("name", Str(name)),
                        ("id", Int(variant as i64)),
                        ("tag", Int(tag as i64)),
                        ("payload", strings(params.iter().map(Ty::label))),
                        ("visibility", visibility(Some(n))),
                        ("attributes", attributes(Some(n))),
                    ],
                ));
            }
        }
        let mut bases = vec![];
        if t.integer() || t.float() {
            bases.push("NumberType".into());
        }
        for imp in &self.symbols.implementations {
            let mut bindings = Sub::new();
            if imp.owner.accepts(t, &mut bindings) {
                bases.push(imp.base.replace_variables(&bindings).label());
            }
        }
        bases.sort();
        bases.dedup();
        let methods = self
            .methods(t)
            .into_iter()
            .map(|id| self.method_info(t, id))
            .collect::<Res<_>>()?;
        Ok(record(
            "TypeInfo",
            [
                ("name", Str(t.label())),
                ("id", Int(id as i64)),
                ("size", Int(layout.size as i64)),
                ("alignment", Int(layout.align as i64)),
                ("visibility", visibility(decl)),
                ("attributes", attributes(decl)),
                (
                    "generics",
                    strings(decl.map(|n| self.generic_names(n)).unwrap_or_default()),
                ),
                ("arguments", strings(t.1.iter().map(Ty::label))),
                ("bases", strings(bases)),
                ("fields", Array(fields, Ty::simple("TypeField"))),
                ("variants", Array(variants, Ty::simple("TypeVariant"))),
                ("methods", Array(methods, Ty::simple("TypeMethod"))),
            ],
        ))
    }
}

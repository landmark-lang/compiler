//! Construction and reflection use concrete types. In particular, the
//! evaluator must substitute the caller's parameters before it chooses a
//! variant, looks up a static method, or initializes an omitted field.
use super::*;
use std::collections::BTreeMap;

impl Eval<'_> {
    pub(super) fn zero(&mut self, t: &Ty) -> Res<Constant> {
        // Validate a by-value graph once, before recursively filling it. An
        // indirect self-reference terminates here as an empty pointer.
        self.semantics().layout(t)?;
        let mut c = self.zero_inner(t)?;
        self.thaw(&mut c)?;
        Ok(c)
    }

    fn zero_inner(&self, t: &Ty) -> Res<Constant> {
        let types = || t.1.iter().map(Ty::label).collect();
        Ok(match t.0.as_str() {
            "Context" => return Err("Context needs an explicit lifetime".into()),
            "boolean" => Constant::Bool(false),
            "string" => Constant::Str(String::new()),
            "Ref" => Constant::Pointer(None, t.1[0].label()),
            "Array" => Constant::Array(vec![], t.1[0].clone()),
            "tuple" => Constant::Tuple(t.1.iter().map(|p| self.zero_inner(p)).collect::<Res<_>>()?),
            _ if t.integer() || t.float() => Constant::Int(0).convert_to(&t.0)?,
            _ if self.semantics().is_enum(t) => {
                let (name, params) = self
                    .semantics()
                    .variants(t)?
                    .into_iter()
                    .next()
                    .ok_or("Missing first variant")?;
                Constant::Variant {
                    owner: t.0.clone(),
                    types: types(),
                    name,
                    tag: 0,
                    fields: params
                        .iter()
                        .map(|p| self.zero_inner(p))
                        .collect::<Res<_>>()?,
                }
            }
            "fn" | "Task" | "Environment" | "Unit" | "any" | "ByteArray" => {
                Constant::Zero(t.clone())
            }
            name if io_object(name) => Constant::Zero(t.clone()),
            _ => {
                let mut fields = BTreeMap::new();
                for (name, ty) in self.semantics().fields(t)? {
                    fields.insert(name, self.zero_inner(&ty)?);
                }
                Constant::Record {
                    owner: t.0.clone(),
                    types: types(),
                    fields,
                }
            }
        })
    }

    pub(super) fn record(&mut self, env: &mut Env, id: NodeId) -> Res<Constant> {
        let obj = self.node(id).as_object_literal().ok_or("Missing literal")?;
        let t = self.semantics().ty(
            obj.data_type.as_ref().ok_or("Missing record type")?,
            &self.sub,
        )?;
        self.semantics().check_literal(&t)?;
        let members = self.semantics().fields(&t)?;
        let mut fields = BTreeMap::new();
        for p in &obj.properties {
            self.symbols
                .field_access(self.a, &self.access, &t.0, &p.name)?;
            let (_, ty) = members
                .iter()
                .find(|(name, _)| name == &p.name)
                .ok_or("Unknown record field")?;
            let v = self
                .take(env, p.value.ok_or("Missing field value")?)?
                .convert_to(&ty.label())?;
            if fields.insert(p.name.clone(), v).is_some() {
                return Err("Duplicate record field".into());
            }
        }
        for (name, ty) in members {
            if let std::collections::btree_map::Entry::Vacant(slot) = fields.entry(name) {
                slot.insert(self.zero(&ty)?);
            }
        }
        Ok(Constant::Record {
            owner: t.0,
            types: t.1.iter().map(Ty::label).collect(),
            fields,
        })
    }

    /// A namespace-qualified call and a type-qualified call share syntax.
    /// Resolve the namespace first to keep import visibility intact.
    pub(super) fn static_member(
        &mut self,
        env: &mut Env,
        r: &LmkPropertyReference,
    ) -> Res<Constant> {
        let head = self.node(r.head.ok_or("Missing static owner")?);
        let member = self.node(r.value.ok_or("Missing static member")?);
        // Arguments to an ordinary method are borrowed. Variant payloads
        // and Ref.of instead take over a named owner's cleanup obligation.
        let name = head
            .type_operand
            .as_ref()
            .map_or(head.id.as_str(), |d| d.typename.as_str());
        let name = self.sub.get(name).map_or(name, |t| t.0.as_str());
        let consumes = name == "Ref" && member.id == "of"
            || self
                .symbols
                .types
                .get(name)
                .and_then(|&id| self.node(id).as_enum())
                .is_some_and(|en| {
                    en.children.children.iter().any(|&i| {
                        self.node(i).as_enum_variant().is_some() && self.node(i).id == member.id
                    })
                });
        let ids = self.arguments(member)?;
        let hints = if ids.iter().any(|&i| self.callback_site(env, i)) {
            let module = self
                .symbols
                .aliases
                .get(&(self.access.ns, head.id.clone()))
                .copied();
            let owner = if module.is_some() {
                Ty::default()
            } else if let Some(d) = &head.type_operand {
                self.semantics().ty(d, &self.sub)?
            } else {
                Ty::simple(name)
            };
            self.callback_hints(env, member, &ids, &owner, false, module)?
        } else {
            vec![]
        };
        let args = ids
            .into_iter()
            .enumerate()
            .map(|(index, i)| {
                if self.callback_site(env, i) {
                    self.contextual_callback(env, i, hints.get(index))
                } else if consumes {
                    self.take(env, i)
                } else {
                    self.expression(env, i)
                }
            })
            .collect::<Res<Vec<_>>>()?;
        let explicit = self.explicit(member)?;
        if let Some(&module) = self.symbols.aliases.get(&(self.access.ns, head.id.clone())) {
            return self.invoke(
                &Ty::default(),
                None,
                Lookup::Named(&member.id, Some(module)),
                args,
                &explicit,
            );
        }
        let t = if let Some(d) = &head.type_operand {
            self.semantics()
                .ty(d, &self.sub)
                .map_err(|msg| format!("Expected concrete enum argument or class type: {msg}"))?
        } else if let Some(t) = self.sub.get(&head.id) {
            t.clone()
        } else if head.id == "Ref" && member.id == "of" && args.len() == 2 {
            Ty::of("Ref", args[1].ty())
        } else {
            self.semantics().ty(
                &DataType {
                    typename: head.id.clone(),
                    type_data: r.head,
                    ..Default::default()
                },
                &self.sub,
            )?
        };
        if self.semantics().is_enum(&t)
            && self
                .semantics()
                .variants(&t)?
                .iter()
                .any(|(name, _)| name == &member.id)
        {
            return self.variant(&t.0, t.1.iter().map(Ty::label).collect(), &member.id, args);
        }
        match (t.0.as_str(), member.id.as_str(), args.as_slice()) {
            ("Ref", "of", [Constant::Context(arena), v]) => {
                let ty = t.1[0].label();
                let i = self.boxed(*arena, v.clone(), ty.clone())?;
                Ok(Constant::Pointer(Some(i), ty))
            }
            ("Array", "ofSize", [Constant::Context(arena), count]) => {
                let count = count.index()?;
                // A hostile count must never request unbounded compiler memory.
                if count > self.storage {
                    return Err("comptime storage quota exceeded".into());
                }
                let elem = t.1[0].clone();
                let zero = self.zero(&elem)?;
                self.array_in(*arena, vec![zero; count], elem)
            }
            _ => self.invoke(&t, None, Lookup::Named(&member.id, None), args, &explicit),
        }
    }

    /// Resolve a type query under the same substitutions as a staged call.
    /// Do not execute the operand of an introspection expression.
    pub(super) fn query(&self, env: &Env, op: AstOp, id: NodeId) -> Res<Constant> {
        let t = self.operand_type(env, id)?;
        Ok(match op {
            Typename => Constant::Str(t.label()),
            TypeOf => Constant::Int(self.symbols.registry.id(&t) as i64),
            SizeOf => Constant::Int(
                self.semantics()
                    .layout(&t)?
                    .size
                    .try_into()
                    .map_err(|_| "Layout too large for int")?,
            ),
            _ => return Err("Invalid type query".into()),
        })
    }

    pub(super) fn operand_type(&self, env: &Env, id: NodeId) -> Res<Ty> {
        let n = self.node(id);
        if let Some(t) = &n.type_operand {
            return self.semantics().ty(t, &self.sub);
        }
        if let Some(ty) = self.sub.get(&n.id) {
            return Ok(ty.clone());
        }
        if let Some((value, _, ty)) = env.get(&n.id).filter(|_| n.as_identifier().is_some()) {
            return if ty.is_empty() {
                Ok(self.read(value)?.ty())
            } else {
                Ok(Ty::from_label(ty))
            };
        }
        if n.kind == AstKind::ContextLiteral {
            return Ok(Ty::simple("Context"));
        }
        if n.as_literal().is_some() {
            return Ok(literal(n)?.ty());
        }
        if let Some(obj) = n.as_object_literal() {
            return self.semantics().ty(
                obj.data_type.as_ref().ok_or("Missing object type")?,
                &self.sub,
            );
        }
        if let Some(r) = n.as_property_reference().filter(|r| !r.is_static) {
            let owner = self.operand_type(env, r.head.ok_or("Missing owner")?)?;
            let field = self.node(r.value.ok_or("Missing member")?);
            if field.as_function_call().is_some() {
                return self.call_type(env, field, &owner, true);
            }
            self.symbols
                .field_access(self.a, &self.access, &owner.0, &field.id)?;
            return self
                .semantics()
                .fields(&owner)?
                .into_iter()
                .find(|(name, _)| name == &field.id)
                .map(|(_, ty)| ty)
                .ok_or_else(|| "Unknown field".into());
        }
        if n.as_function_call().is_some() {
            return self.call_type(env, n, &Ty::default(), false);
        }
        self.semantics().ty(
            &DataType {
                typename: n.id.clone(),
                type_data: Some(id),
                ..Default::default()
            },
            &self.sub,
        )
    }

    fn call_type(&self, env: &Env, n: &AstNode, owner: &Ty, receiver: bool) -> Res<Ty> {
        use crate::semantic::calls::{Argument, Call};
        let args = self
            .arguments(n)?
            .into_iter()
            .map(|id| {
                Ok(Argument {
                    ty: self.operand_type(env, id)?,
                    known: None,
                })
            })
            .collect::<Res<Vec<_>>>()?;
        let call = self.semantics().select(Call {
            access: &self.access,
            owner,
            receiver: receiver.then_some(true),
            known_receiver: receiver,
            lookup: Lookup::Named(&n.id, None),
            args: &args,
            explicit: &self.explicit(n)?,
        })?;
        Ok(call.sig.result)
    }
}

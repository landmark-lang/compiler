//! Run a bound call in a private interpreter frame. All argument evaluation
//! precedes overload selection. The caller retains its own receiver, lexical
//! access, generic bindings and source position on every return path.
use super::*;
use crate::semantic::calls::{Argument, BoundCall, Call};

impl Eval<'_> {
    /// An explicit template may itself refer to a caller's generic parameters.
    pub(super) fn explicit(&self, n: &AstNode) -> Res<Vec<Ty>> {
        n.as_function_call()
            .and_then(|c| c.generic_template.as_ref())
            .into_iter()
            .flat_map(|g| &g.list)
            .map(|d| self.semantics().ty(d, &self.sub))
            .collect()
    }

    /// Collect contextual signatures before evaluating arguments. Type-only
    /// inspection preserves the source order of effects and capture snapshots.
    pub(super) fn callback_hints(
        &self,
        env: &Env,
        n: &AstNode,
        ids: &[NodeId],
        owner: &Ty,
        instance: bool,
        module: Option<NodeId>,
    ) -> Res<Vec<Ty>> {
        let args = ids
            .iter()
            .map(|&id| Argument {
                ty: if self.node(id).as_function().is_some() {
                    self.semantics()
                        .callback_shape(id, &self.sub)
                        .unwrap_or_default()
                } else {
                    self.operand_type(env, id).unwrap_or_default()
                },
                known: None,
            })
            .collect::<Vec<_>>();
        Ok(self.semantics().argument_hints(
            Call {
                access: &self.access,
                owner,
                receiver: instance.then_some(true),
                known_receiver: instance,
                lookup: Lookup::Named(&n.id, module),
                args: &args,
                explicit: &self.explicit(n)?,
            },
            None,
        ))
    }

    pub(super) fn invoke(
        &mut self,
        owner: &Ty,
        receiver: Option<Constant>,
        lookup: Lookup<'_>,
        args: Vec<Constant>,
        explicit: &[Ty],
    ) -> Res<Constant> {
        self.branch()?;
        if self.depth >= 64 {
            return Err("comptime recursion limit exceeded".into());
        }
        let arguments = args
            .iter()
            .map(|v| Argument {
                ty: v.ty(),
                known: Some(v),
            })
            .collect::<Vec<_>>();
        let mutable = receiver
            .as_ref()
            .map(|v| matches!(v,Constant::Location(i) if self.cells[*i].writable));
        let BoundCall { id, sub, sig } = self.semantics().select(Call {
            access: &self.access,
            owner,
            receiver: mutable,
            known_receiver: receiver.is_some(),
            lookup,
            args: &arguments,
            explicit,
        })?;
        if self.semantics().destructor(owner) == Some(id) {
            if let Some(Constant::Location(slot)) = &receiver {
                if self.owners.remove(slot) {
                    let value = self.cells[*slot]
                        .value
                        .take()
                        .ok_or("Owner already moved")?;
                    self.dispose(value)?;
                    return Ok(Constant::Unit);
                }
            }
        }
        let fun = self.node(id);
        if let Some(c) =
            attr(fun, "intrinsic").and_then(|op| target_constant(self.symbols.target, op))
        {
            return Ok(c);
        }
        // Each call owns its arrays. A staged mutation must never edit a
        // subsequent descriptor or affect the runtime's type table.
        if attr(fun, "intrinsic") == Some("type_info") {
            let mut value = self
                .semantics()
                .describe(sub.get("T").ok_or("Missing reflected type")?)?;
            self.thaw(&mut value)?;
            return Ok(value);
        }
        if attr(fun, "intrinsic") == Some("type_lookup") {
            let ty = args
                .get(1)
                .and_then(|v| v.index().ok())
                .and_then(|id| self.symbols.registry.lookup(id));
            let types = vec!["TypeInfo".into()];
            if let Some(ty) = ty {
                let mut value = self.semantics().describe(&ty)?;
                self.thaw(&mut value)?;
                return self.variant("Option", types, "Some", vec![value]);
            }
            return self.variant("Option", types, "None", vec![]);
        }
        if attr(fun, "intrinsic") == Some("raise") {
            return self.raise(args.into_iter().next().ok_or("Missing error")?);
        }
        // Pure UTF-8 byte observations are also available to staged
        // comparators. Check the same bounds as lm_byte_at and never
        // execute a foreign or unsafe implementation during staging.
        if fun.flags & (FLAG_EXTERNAL | FLAG_UNSAFE) == 0 {
            // Staged strings represent UTF-8 text. A byte range that splits
            // a scalar is legal at runtime but cannot become a text constant.
            if attr(fun, "native") == Some("lm_text_range") {
                if let [Constant::Context(_), Constant::Str(text), start, end] = args.as_slice() {
                    let slice = text
                        .get(start.index()?..end.index()?)
                        .ok_or("Invalid UTF-8 string range at compile time")?;
                    self.charge_storage(slice.len())?;
                    return Ok(Constant::Str(slice.to_owned()));
                }
            }
            if let (Some("lm_byte_length" | "lm_byte_at"), Some(source)) =
                (attr(fun, "native"), receiver.as_ref())
            {
                if let Constant::Str(text) = self.read(source)? {
                    return match args.as_slice() {
                        [] => Ok(Constant::Int(text.len() as i64)),
                        [index] => text
                            .as_bytes()
                            .get(index.index()?)
                            .map(|b| Constant::Integer(*b as u128, "byte".into()))
                            .ok_or_else(|| "String byte index out of bounds".into()),
                        _ => Err("Invalid string byte access".into()),
                    };
                }
            }
        }
        // Preserve squareRoot in staged expressions after switching its
        // runtime implementation to libm. Model only the pure operation
        // here and keep the evaluator's finite-number rule.
        if attr(fun, "native") == Some("sqrt") {
            if let [value] = args.as_slice() {
                if let Constant::Float(x) = value.convert_to("float64")? {
                    let root = x.sqrt();
                    if !root.is_finite() {
                        return Err("Non-finite comptime float".into());
                    }
                    return Ok(Constant::Float(root));
                }
            }
        }
        if fun.flags & (FLAG_EXTERNAL | FLAG_UNSAFE) != 0
            || attr(fun, "intrinsic").is_some()
            || attr(fun, "native").is_some()
        {
            return Err(format!("Runtime-only call in comptime: {}", fun.id));
        }
        let f = fun.as_function().unwrap();
        let mut local = Env::new();
        let object = receiver.as_ref().map(|r| match r {
            Constant::Location(i) => self.cells[*i].arena,
            _ => self.regions.frame.destination,
        });
        let frame = self.regions.enter(&args, object);
        if let Some(value) = receiver {
            // A nonmutating method cannot use its caller's write capability.
            let value = if sig.mutable {
                value
            } else {
                self.read(&value)?
            };
            local.insert("this".into(), (value, sig.mutable, owner.label()));
        }
        for ((&pid, value), ty) in f
            .params
            .iter()
            .skip(usize::from(sig.receiver))
            .zip(args)
            .zip(&sig.params)
        {
            let p = self.node(pid);
            let ty = ty.label();
            local.insert(
                p.id.clone(),
                (value.convert_to(&ty)?, p.flags & FLAG_MUTABLE != 0, ty),
            );
        }
        self.depth += 1;
        let access = std::mem::replace(
            &mut self.access,
            Access::new(fun.context.unwrap_or(NULL_NODE), &owner.0),
        );
        let old = std::mem::replace(&mut self.sub, sub);
        let result_type = std::mem::replace(&mut self.return_type, sig.result.clone());
        let flow = self.block(&mut local, &f.children);
        let flow = self.leave_frame(frame, flow);
        self.return_type = result_type;
        if flow.is_err() {
            self.trace_failure(fun, &sig.result);
        }
        self.sub = old;
        self.access = access;
        self.depth -= 1;
        let result = match flow {
            Ok(Flow::Return(value)) => value.convert_to(&sig.result.label()),
            Ok(Flow::Next) if sig.result.is("void") => Ok(Constant::Unit),
            Ok(_) => Err("Missing compile-time return".into()),
            Err(msg) => Err(msg),
        };
        result.map_err(|msg| {
            format!(
                "{msg}\n  in comptime {} at {}:{}:{}",
                fun.id, fun.source, fun.line, fun.column
            )
        })
    }
}

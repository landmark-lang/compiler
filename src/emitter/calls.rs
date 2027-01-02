//! Call resolution shared by ordinary calls, operators and standard-library methods.

use super::*;

impl Generator<'_> {
    /// Resolve static namespace access, enum construction, fields and methods.
    /// A field keeps the addressability and write permissions of its receiver.
    pub(super) fn member(
        &mut self,
        s: &Scope,
        r: &LmkPropertyReference,
        expected: Option<&Ty>,
    ) -> Res<Value> {
        let head = r.head.unwrap();
        let h = self.node(head);
        let member = self.node(r.value.unwrap());
        let name = &member.id;
        let mut ns = None;
        let (ty, receiver) = if r.is_static {
            if let Some(&alias) = self.symbols.aliases.get(&(s.ns, h.id.clone())) {
                ns = Some(alias);
                (Ty::default(), None)
            } else {
                let ty = if let Some(d) = &h.type_operand {
                    self.ty(d, &s.sub)?
                } else if let Some(t) = s.sub.get(&h.id) {
                    t.clone()
                } else if let Some(t) = expected.filter(|t| t.is(&h.id)) {
                    t.clone()
                } else {
                    Ty::simple(&self.symbols.type_key(s.ns, &h.id)?)
                };
                (ty, None)
            }
        } else {
            let recv = self.expr(s, head, None)?;
            (recv.ty.clone(), Some(recv))
        };
        if self.facts.is_some() && ns.is_none() && (s.worker || member.as_function_call().is_none())
        {
            let candidates = self.member_candidates(s, &ty, r.is_static);
            if let Some(facts) = self.facts.as_mut() {
                if s.worker {
                    facts.worker_sites.insert(r.value.unwrap());
                }
                facts
                    .members
                    .entry(r.value.unwrap())
                    .or_default()
                    .extend(candidates);
            }
        }
        if let Some(facts) = self.facts.as_mut() {
            // A static owner bypasses expr(), so explicitly record each
            // concrete Self instantiation at the keyword's own location.
            if r.is_static && h.id == "Self" {
                facts.types.entry(head).or_default().insert(ty.clone());
                if let Some(&declaration) = self.symbols.types.get(&ty.0) {
                    facts.calls.entry(head).or_default().insert(declaration);
                }
            }
            facts
                .receivers
                .entry(r.value.unwrap())
                .or_default()
                .insert(ty.clone());
        }
        let call = member.as_function_call();
        if let Some(module) = ns.filter(|_| call.is_none()) {
            self.symbols.global_access(self.a, s.ns, module, name)?;
            return self
                .globals
                .get(&(module, name.clone()))
                .cloned()
                .ok_or_else(|| format!("Unknown module value {name}"));
        }
        let explicit: Vec<Ty> = call
            .and_then(|c| c.generic_template.as_ref())
            .into_iter()
            .flat_map(|g| &g.list)
            .map(|d| self.ty(d, &s.sub))
            .collect::<Res<_>>()?;
        let field = if receiver.is_some() {
            self.fields(&ty)?
                .into_iter()
                .find(|(field, _)| field == name)
        } else {
            None
        };
        let mut args = vec![];
        if let Some(c) = call {
            // #stringify opts the final array literal into explicit element
            // casts. Resolve the call shape before touching any element. An
            // overload with a different policy must not change inference.
            let ids = self.args(c);
            let stringify = ns.is_none()
                && ids
                    .last()
                    .is_some_and(|&id| self.node(id).kind == AstKind::ListLiteral)
                && self.stringify_argument(&ty, name, receiver.is_some(), ids.len());
            let access = s.access();
            args = self.lower_arguments(
                s,
                &ids,
                Call {
                    access: &access,
                    owner: &ty,
                    receiver: receiver.as_ref().map(|r| r.writable),
                    known_receiver: receiver.as_ref().is_some_and(|r| r.constant.is_some()),
                    lookup: Lookup::Named(name, ns),
                    args: &[],
                    explicit: &explicit,
                },
                expected,
                stringify,
                field.as_ref().map(|(_, t)| t),
            )?;
        }
        if r.is_static
            && self.is_enum(&ty)
            && self
                .node(self.symbols.types[&ty.0])
                .as_enum()
                .unwrap()
                .children
                .children
                .iter()
                .any(|&i| self.node(i).id == *name && self.node(i).kind == AstKind::EnumVariant)
        {
            return self.construct(s, ty, name, args);
        }
        if let Some(recv) = &receiver {
            if let Some((_, t)) = field {
                let mut field = Value::new(t, format!("({}).f_{name}", recv.code));
                let assignable = self
                    .symbols
                    .field_access(self.a, &s.access(), &ty.0, name)?;
                field.storage = recv.storage.clone();
                field.place = recv.place && assignable;
                field.writable = recv.writable && assignable;
                return if call.is_some() {
                    self.call_value(s, field, args)
                } else {
                    Ok(field)
                };
            }
        }
        if call.is_none() {
            return Err(format!("Unknown field {}.{name}", ty.label()));
        }
        let mut owner = ty;
        if owner.is("Ref") && owner.1.is_empty() {
            if let Some(t) = expected.filter(|t| t.is("Ref")) {
                owner = t.clone();
            } else if let Some(val) = args.last() {
                owner = Ty::of("Ref", val.ty.clone());
            }
        }
        self.invoke_expected(
            s,
            owner,
            receiver,
            Lookup::Named(name, ns),
            args,
            explicit,
            expected,
        )
    }

    /// Ordinary arrays retain homogeneous inference. For annotated
    /// methods, an empty literal also has a well-defined Array[string] type.
    fn stringify_argument(&self, owner: &Ty, name: &str, instance: bool, arity: usize) -> bool {
        let mut candidates = self
            .symbols
            .candidates(&owner.0, name)
            .into_iter()
            .filter(|&id| {
                let params = &self.node(id).as_function().unwrap().params;
                self.symbols.applicable(id, owner)
                    && params.len() == arity + usize::from(instance)
                    && params.first().is_some_and(|&p| self.node(p).id == "this") == instance
            });
        candidates
            .next()
            .is_some_and(|id| attr(self.node(id), "stringify").is_some())
            && candidates.all(|id| attr(self.node(id), "stringify").is_some())
    }

    /// Completion uses the same access rules and owner substitutions as a
    /// call, but there may be no arguments yet. Keep every applicable
    /// overload until a call is bound. Generic methods can still be listed
    /// before their method-level parameters are known.
    fn member_candidates(&self, s: &Scope, ty: &Ty, is_static: bool) -> BTreeMap<NodeId, String> {
        let mut result = BTreeMap::new();
        let access = s.access();
        let ctx = self.semantics();
        let owner = ctx.owner(ty).ok();
        for ((key, _), methods) in &self.symbols.functions {
            if key != &ty.0 {
                continue;
            }
            for &id in methods {
                let n = self.node(id);
                let f = n.as_function().unwrap();
                let instance = f.params.first().is_some_and(|&p| self.node(p).id == "this");
                if instance == is_static
                    || !self.symbols.applicable(id, ty)
                    || access.check(&self.symbols, n, key).is_err()
                {
                    continue;
                }
                let detail = owner
                    .as_ref()
                    .and_then(|sub| ctx.signature(id, sub).ok())
                    .map_or_else(
                        || format!("fn {}", n.id),
                        |sig| {
                            format!(
                                "fn {}({}): {}",
                                n.id,
                                sig.params
                                    .iter()
                                    .map(Ty::label)
                                    .collect::<Vec<_>>()
                                    .join(", "),
                                sig.result.label()
                            )
                        },
                    );
                result.insert(id, detail);
            }
        }
        if let Some(&owner) = self.symbols.types.get(&ty.0) {
            let n = self.node(owner);
            let children = n
                .as_class()
                .map(|c| &c.children)
                .or_else(|| n.as_enum().map(|e| &e.children));
            if let Some(children) = children {
                let fields = if is_static {
                    vec![]
                } else {
                    ctx.fields(ty).unwrap_or_default()
                };
                for &id in &children.children {
                    let member = self.node(id);
                    if access.check(&self.symbols, member, &ty.0).is_err() {
                        continue;
                    }
                    if is_static && member.as_enum_variant().is_some() {
                        result.insert(id, member.id.clone());
                    }
                    if !is_static && member.as_variable().is_some() {
                        if let Some((_, t)) = fields.iter().find(|(name, _)| name == &member.id) {
                            result.insert(id, format!("{}: {}", member.id, t.label()));
                        }
                    }
                }
            }
        }
        result
    }

    /// Classify a call before overload selection. Calls through a stored value,
    /// enum constructors and required compile-time calls each have a distinct
    /// lowering path.
    pub(super) fn call(
        &mut self,
        s: &Scope,
        id: NodeId,
        c: &LmkFunctionCall,
        expected: Option<&Ty>,
    ) -> Res<Value> {
        let name = &self.node(id).id;
        if matches!(name.as_str(), "try" | "catch") {
            if self.freestanding {
                return Err("Freestanding has no task error boundary".into());
            }
            return self.recover(s, id, c, name == "catch");
        }
        let mut types = vec![];
        if let Some(g) = &c.generic_template {
            for d in &g.list {
                types.push(self.ty(d, &s.sub)?);
            }
        }
        let candidates = self.symbols.free_functions(self.a, s.ns, name);
        let ids = self.args(c);
        let callee = if name.is_empty() {
            let target = c.tagged.ok_or("Missing callee")?;
            if self.node(target).as_function().is_some() {
                let args = ids
                    .iter()
                    .map(|&v| self.expr(s, v, None))
                    .collect::<Res<Vec<_>>>()?;
                let mut types = args.iter().map(|v| v.ty.clone()).collect::<Vec<_>>();
                types.push(expected.cloned().unwrap_or_default());
                let callee = self.expr(s, target, Some(&Ty("fn".into(), types)))?;
                return self.call_value(s, callee, args);
            }
            Some(self.expr(s, target, None)?)
        } else {
            None
        };
        let access = s.access();
        let args = self.lower_arguments(
            s,
            &ids,
            Call {
                access: &access,
                owner: &Ty::default(),
                receiver: None,
                known_receiver: false,
                lookup: Lookup::Named(name, None),
                args: &[],
                explicit: &types,
            },
            expected,
            false,
            callee.as_ref().or_else(|| s.vars.get(name)).map(|v| &v.ty),
        )?;
        if let Some(callee) = callee {
            return self.call_value(s, callee, args);
        }
        if let Some(var) = s.vars.get(name) {
            return self.call_value(s, var.clone(), args);
        }
        if name == "panic" && args.len() == 1 && args[0].ty.is("string") {
            return Ok(Value::new(
                Ty::simple("Never"),
                format!("lm_panic({})", args[0].code),
            ));
        }
        if name == "Some" && args.len() == 1 {
            let t = expected
                .filter(|t| t.is("Option"))
                .cloned()
                .unwrap_or_else(|| Ty::of("Option", args[0].ty.clone()));
            return self.construct(s, t, name, args);
        }
        if let Some(t) = expected.filter(|t| self.is_enum(t)) {
            if self.variants(t)?.iter().any(|v| v.0 == *name) {
                return self.construct(s, t.clone(), name, args);
            }
        }
        if candidates
            .iter()
            .any(|&i| self.node(i).flags & FLAG_COMPTIME != 0)
        {
            return self.evaluate(s, id);
        }
        self.invoke_expected(
            s,
            Ty::default(),
            None,
            Lookup::Named(name, None),
            args,
            types,
            expected,
        )
    }
    /// Gather evidence from ordinary arguments before typing callbacks, even
    /// when the callback comes first. Only code construction is deferred.
    /// The resulting values keep their source slots for runtime sequencing.
    fn lower_arguments(
        &mut self,
        s: &Scope,
        ids: &[NodeId],
        call: Call<'_>,
        expected: Option<&Ty>,
        stringify: bool,
        callee: Option<&Ty>,
    ) -> Res<Vec<Value>> {
        let candidates = match call.lookup {
            Lookup::Named(name, None) if call.owner.0.is_empty() => {
                self.symbols.free_functions(self.a, s.ns, name)
            }
            _ => vec![],
        };
        let mut values = vec![None; ids.len()];
        let mut pending = vec![];
        let mut shapes = vec![Ty::default(); ids.len()];
        for (i, &id) in ids.iter().enumerate() {
            let node = self.node(id);
            let staged = candidates.len() == 1
                && self
                    .node(candidates[0])
                    .as_function()
                    .unwrap()
                    .params
                    .get(i)
                    .is_some_and(|&p| self.node(p).flags & FLAG_COMPTIME != 0);
            let value = if staged {
                self.evaluate(s, id)?
            } else if stringify && i + 1 == ids.len() {
                let target = Ty::of("Array", Ty::simple("string"));
                self.aggregate(s, id, node.as_block().unwrap(), Some(&target), true)?
            } else if node.as_function().is_some()
                || (node
                    .as_function_call()
                    .is_some_and(|c| c.arguments.is_empty() && c.generic_template.is_none())
                    && self
                        .symbols
                        .free_functions(self.a, s.ns, &node.id)
                        .iter()
                        .any(|&id| {
                            self.node(id)
                                .as_function()
                                .unwrap()
                                .generic_template
                                .is_some()
                        }))
                || (node.kind == AstKind::ListLiteral
                    && node.as_block().unwrap().children.is_empty())
                || (node.as_identifier().is_some() && !s.vars.contains_key(&node.id))
            {
                if node.as_function().is_some() {
                    shapes[i] = self.semantics().callback_shape(id, &s.sub)?;
                }
                pending.push(i);
                continue;
            } else {
                self.expr(s, id, None)?
            };
            values[i] = Some(value);
        }
        while !pending.is_empty() {
            let hints = if let Some(ty) = callee.filter(|ty| ty.is("fn")) {
                ty.1.clone()
            } else {
                let args = values
                    .iter()
                    .zip(&shapes)
                    .map(|(value, shape)| Argument {
                        ty: value
                            .as_ref()
                            .map(|v| v.ty.clone())
                            .unwrap_or_else(|| shape.clone()),
                        known: value.as_ref().and_then(|v| v.constant.as_ref()),
                    })
                    .collect::<Vec<_>>();
                self.semantics().argument_hints(
                    Call {
                        args: &args,
                        ..call
                    },
                    expected,
                )
            };
            // A producer callback can supply the missing input type of a
            // consumer callback. Prefer one whose parameters are all known.
            let index = pending
                .iter()
                .position(|&i| {
                    let Some(f) = self.node(ids[i]).as_function() else {
                        return hints.get(i).is_some_and(Ty::concrete);
                    };
                    f.params.iter().enumerate().all(|(j, &pid)| {
                        self.node(pid).as_variable().unwrap().data_type.is_some()
                            || hints
                                .get(i)
                                .and_then(|t| t.1.get(j))
                                .is_some_and(Ty::concrete)
                    })
                })
                .unwrap_or(0);
            let i = pending.remove(index);
            let hint = hints.get(i).filter(|t| t.concrete() || t.is("fn"));
            values[i] = Some(self.expr(s, ids[i], hint)?);
        }
        Ok(values.into_iter().map(Option::unwrap).collect())
    }

    /// Evaluate the callback once, check that it has an entry point, then
    /// pass its environment and arguments using the exact function signature.
    pub(super) fn call_value(&mut self, s: &Scope, callee: Value, args: Vec<Value>) -> Res<Value> {
        if !callee.ty.is("fn") {
            return Err("Expected callable value".into());
        }
        let (result, params) = callee.ty.1.split_last().unwrap();
        if params.len() != args.len() {
            return Err("Incorrect callback argument count".into());
        }
        let mut code = format!(
            "({{ {} callback={}; if(!callback.call) lm_fail(\"Unassigned callback\"); ",
            callee.ty.c(),
            callee.code
        );
        let mut list = String::new();
        for (i, (t, v)) in params.iter().zip(args).enumerate() {
            let argument = self.convert(v, t, false)?;
            code += &self.temporary_binding(&format!("arg{i}"), &argument, result, false)?;
            list += &format!(",arg{i}");
        }
        Ok(Value::new(
            result.clone(),
            format!(
                "{code}{} }})",
                s.checked_call(result, format!("callback.call(callback.env{list})"))
            ),
        ))
    }
    /// Select a visible overload and emit a call to its specialization.
    ///
    /// Prefer fewer conversions and then a declaration in the caller's module.
    /// Reject ties. Bind compiler-known arguments before building the C argument
    /// list. Sequencing the remaining expressions into temporaries preserves
    /// Landmark evaluation order independently of C argument evaluation order.
    pub(super) fn invoke(
        &mut self,
        s: &Scope,
        owner: Ty,
        receiver: Option<Value>,
        lookup: Lookup<'_>,
        args: Vec<Value>,
        explicit: Vec<Ty>,
    ) -> Res<Value> {
        self.invoke_expected(s, owner, receiver, lookup, args, explicit, None)
    }

    /// A binding, return or callback may supply the only evidence for a
    /// generic variable appearing solely in the result.
    #[allow(clippy::too_many_arguments)]
    fn invoke_expected(
        &mut self,
        s: &Scope,
        owner: Ty,
        receiver: Option<Value>,
        lookup: Lookup<'_>,
        args: Vec<Value>,
        explicit: Vec<Ty>,
        expected: Option<&Ty>,
    ) -> Res<Value> {
        let arguments = args
            .iter()
            .map(|v| Argument {
                ty: v.ty.clone(),
                known: v.constant.as_ref(),
            })
            .collect::<Vec<_>>();
        let access = s.access();
        let call = Call {
            access: &access,
            owner: &owner,
            receiver: receiver.as_ref().map(|v| v.writable),
            known_receiver: receiver.as_ref().is_some_and(|v| v.constant.is_some()),
            lookup,
            args: &arguments,
            explicit: &explicit,
        };
        let mut bound = self.semantics().select_expected(call, expected)?;
        // Staging #stringify on a known string is optional. Leave room for
        // required comptime calls in packages with hundreds of templates.
        // Rebind the already evaluated arguments, never their expressions.
        if call.known_receiver
            && owner.is("string")
            && self.specializations.len() >= SPECIALIZATION_LIMIT / 2
            && attr(self.node(bound.id), "stringify").is_some()
        {
            if let Ok(fallback) = self.semantics().select(Call {
                known_receiver: false,
                ..call
            }) {
                if fallback.sig.params == bound.sig.params
                    && fallback.sig.result == bound.sig.result
                    && attr(self.node(fallback.id), "stringify").is_some()
                {
                    bound = fallback;
                }
            }
        }
        let BoundCall { id, sub, sig } = bound;
        if let Some(facts) = self.facts.as_mut() {
            if let Some(site) = facts.site {
                let target = self
                    .a
                    .get(site)
                    .and_then(|n| n.as_property_reference())
                    .and_then(|r| r.value)
                    .unwrap_or(site);
                facts.calls.entry(target).or_default().insert(id);
                if s.initializing_global
                    && attr(self.a.get(id).unwrap(), "intrinsic") == Some("thread_start")
                {
                    facts.global_thread_starts.insert(target);
                }
            }
        }
        let n = self.node(id);
        if n.flags & (FLAG_UNSAFE | FLAG_EXTERNAL) != 0 && !s.allow_unsafe {
            return Err(format!(
                "Call to {} requires an unsafe block or unsafe fn",
                n.id
            ));
        }
        if let Some(c) =
            attr(n, "intrinsic").and_then(|op| optimizer::target_constant(self.symbols.target, op))
        {
            return Ok(self.constant(c));
        }
        // Only the target header's array and string primitives have a
        // freestanding ABI. Re-entering main could reuse literal storage.
        if self.freestanding
            && (n.id == "main"
                || n.flags & FLAG_EXTERNAL != 0
                || self.symbols.bridges.contains_key(&id)
                || attr(n, "native").is_some_and(|symbol| symbol != "lm_count")
                || attr(n, "intrinsic").is_some_and(|op| !matches!(op, "get" | "set" | "equal")))
        {
            return Err(format!(
                "Freestanding cannot call {} (hosted service, foreign symbol or entry point)",
                n.id
            ));
        }
        if s.worker && !worker::permitted_method(n) {
            return Err("Worker isolation permits only synchronized handle operations".into());
        }
        let args = args
            .into_iter()
            .zip(&sig.params)
            .map(|(v, t)| self.convert(v, t, false))
            .collect::<Res<Vec<_>>>()?;
        let mut known = BTreeMap::new();
        // Keep the ordinary receiver ABI and its evaluation order. Only
        // the specialization key and the body's staging environment change.
        if let Some(value) = &receiver {
            let pid = n.as_function().unwrap().params[0];
            if self.node(pid).flags & FLAG_COMPTIME != 0 {
                known.insert(
                    pid,
                    value.constant.clone().ok_or("Missing comptime receiver")?,
                );
            }
        }
        let mut runtime_args = vec![];
        for (&pid, v) in n
            .as_function()
            .unwrap()
            .params
            .iter()
            .skip(sig.receiver as usize)
            .zip(&args)
        {
            if self.node(pid).flags & FLAG_COMPTIME != 0 {
                known.insert(
                    pid,
                    v.constant.clone().ok_or_else(|| {
                        format!("{} must be known at compile time", self.node(pid).id)
                    })?,
                );
            } else {
                runtime_args.push(v);
            }
        }
        self.register(&sig.result)?;
        if let Some(op) = attr(n, "intrinsic") {
            // A static query needs no runtime table. A dynamic lookup must
            // wait until all reachable specializations have been discovered.
            if op == "type_info" {
                let ty = sub.get("T").ok_or("Missing reflected type")?;
                self.register(ty)?;
                let mut descriptor = self.constant(self.semantics().describe(ty)?);
                descriptor.code = format!(
                    "({{ LM_FRAME(NULL,lm_context({})); {}; }})",
                    args[0].code, descriptor.code
                );
                descriptor.constant = None;
                return Ok(descriptor);
            }
            if op == "type_lookup" {
                if self.seen.insert("lm_type_lookup".into()) {
                    self.prototypes +=
                        &format!("static {} lm_type_lookup(int64_t id);\n", sig.result.c());
                }
                return Ok(Value::new(
                    sig.result,
                    format!(
                        "({{ lmk_Lifetime *where=lm_context({}); int64_t key={}; LM_FRAME(NULL,where); lm_type_lookup(key); }})",
                        args[0].code,args[1].code
                    ),
                ));
            }
            let mut out = self.intrinsic(op, receiver, args, sig.result.clone())?;
            if op == "channel_wait_receive" {
                out.code = format!("({{{}}})", s.checked_call(&sig.result, out.code));
            }
            if matches!(op, "raise" | "write" | "delete" | "set") {
                out.code = format!("({{ (void)({}); {} (void)0; }})", out.code, s.checkpoint());
            }
            return Ok(out);
        }
        if let Some(bridge) = self.symbols.bridges.get(&id) {
            // The bridge has its own C signature. Never emit a second, unchecked
            // prototype from Landmark's internal string or array representation.
            if self.seen.insert(bridge.name.clone()) {
                self.prototypes += &bridge.prototype;
            }
            let (setup, call) =
                bridge.call(id, runtime_args.iter().map(|v| (&v.ty, v.code.as_str())));
            let body = s.checked_call(&sig.result, call);
            return Ok(Value::new(sig.result, format!("({{ {setup}{body} }})")));
        }
        let sig = self.specialize(id, sub, None, &known)?;
        // Specialize first so access checks, body diagnostics and editor
        // facts are identical at every level. A named receiver is evaluated
        // once. Keep temporary cleanup and unsafe/native calls untouched.
        if self.level >= 2
            && !self.freestanding
            && !s.allow_unsafe
            && !s.worker
            && known.is_empty()
            && n.flags & (FLAG_UNSAFE | FLAG_EXPORTED | FLAG_NATIVE | FLAG_EXTERNAL) == 0
            && attr(n, "native").is_none()
        {
            if let Some(recv) = receiver.as_ref().filter(|v| v.place) {
                if let Some(field) = self.getter_field(n.as_function().unwrap(), &sig, &owner) {
                    return Ok(Value::new(sig.result, format!("({}).f_{field}", recv.code)));
                }
            }
        }
        let mut pre = String::new();
        let mut values = vec![];
        // Mutating native string calls replace their backing buffer. Track
        // the destination of the receiver even when it is a captured field.
        let receiver_owner = receiver
            .as_ref()
            .and_then(|v| v.storage.clone())
            .unwrap_or_else(|| "lm_region_of(recv)".into());
        if let Some(x) = receiver {
            if x.place {
                pre += &format!("{} *recv=&({}); ", owner.c(), x.code);
            } else {
                // A temporary such as tryRead().isSome() must release the
                // active guard even though no local variable was declared.
                let explicit_drop = self.semantics().destructor(&owner) == Some(id);
                pre += &self.temporary_binding("temp", &x, &sig.result, explicit_drop)?;
                pre += &format!("{} *recv=&temp; ", owner.c());
            }
            if self.semantics().destructor(&owner) == Some(id) {
                if let Some(flag) = x.owner_flag {
                    // Manual destruction of a lexical owner consumes its
                    // complete cleanup, including fields and active payloads.
                    let drop = self
                        .drop_helper(&owner)?
                        .ok_or("Missing owner destructor")?;
                    return Ok(Value::new(
                        Ty::simple("void"),
                        format!(
                            "({{ {pre}{flag}=false; {drop}(recv); {} (void)0; }})",
                            s.checkpoint()
                        ),
                    ));
                }
            }
            values.push("recv".into());
        }
        for (i, v) in runtime_args.iter().enumerate() {
            let name = format!("arg_{id}_{i}");
            pre += &self.temporary_binding(&name, v, &sig.result, false)?;
            values.push(name);
        }
        // A native allocator gets its first Context through the task frame.
        // Context methods themselves receive an ordinary pointer to self.
        if let Some(native) = attr(n, "native") {
            if runtime_args.first().is_some_and(|v| v.ty.is("Context")) {
                let arena = values.remove(sig.receiver as usize);
                if matches!(native, "lm_append" | "lm_append_code") {
                    pre += &format!("lm_region_depend({receiver_owner},{arena}); ");
                }
                pre += &format!("LM_FRAME(NULL,lm_context({arena})); ");
            }
        }
        Ok(Value::new(
            sig.result.clone(),
            format!(
                "({{ {pre}{} }})",
                s.checked_call(&sig.result, format!("{}({})", sig.name, values.join(", ")))
            ),
        ))
    }
    /// Adapt the concrete closure ABI to the runtime's erased work callback.
    ///
    /// Copy the closure descriptor before enqueueing. The scheduler may not
    /// start the callback until the function returning the task has exited.
    /// The typed adapter writes into storage supplied by the completer.
    fn spawn_adapter(&mut self, work: &Value, result: &Ty, group: Option<&str>) -> Res<String> {
        let [ret] = work.ty.1.as_slice() else {
            return Err("spawn requires a zero-argument function".into());
        };
        if !work.ty.is("fn") || !(ret == result || (ret.is("void") && result.is("Unit"))) {
            return Err("Incorrect task result type".into());
        }
        let adapter = format!("lm_work_{}", work.ty.key());
        let callback = work.ty.c();
        let output = result.c();
        if self.seen.insert(adapter.clone()) {
            let call = if ret.is("void") {
                "job.call(job.env); *(uint8_t *)out=0;".to_owned()
            } else {
                format!("*({output} *)out=job.call(job.env);")
            };
            self.body+=&format!("static void {adapter}(void *raw,void *out) {{ {callback} job=*({callback} *)raw; {call} }}\n");
        }
        let start = group
            .map(|g| format!("lm_group_spawn({g},"))
            .unwrap_or_else(|| "lm_spawn(".into());
        Ok(format!(
            r#"({{ {callback} *job=lm_new_block(sizeof(*job)); *job={}; if(!job->call) lm_fail("Unassigned task callback"); {start}{adapter},job,sizeof({output})); }})"#,
            work.code
        ))
    }

    /// Lower a standard-library intrinsic after overload selection and conversion.
    /// Validate its arity and receiver before indexing the argument list. The
    /// reference read path checks the full pointee range before loading it.
    fn intrinsic(
        &mut self,
        op: &str,
        receiver: Option<Value>,
        args: Vec<Value>,
        result: Ty,
    ) -> Res<Value> {
        // Evaluate the receiver before its arguments. A nested argument
        // can suspend, so materialize each argument exactly once.
        let mut pre = String::new();
        let r = if let Some(value) = &receiver {
            pre += &format!("{} native_self={}; ", value.ty.c(), value.code);
            "native_self"
        } else {
            ""
        };
        let mut args = args;
        for (i, v) in args.iter_mut().enumerate() {
            let name = format!("native_arg_{i}");
            let expr = if op == "box" && i == 1 || op == "write" || op == "set" && i == 1 {
                v.transfer()
            } else {
                v.code.clone()
            };
            let expr = if i == 1
                && v.inline_capture
                && matches!(
                    op,
                    "spawn" | "group_spawn" | "task_then" | "task_catch" | "box"
                ) {
                format!("({{ LM_FRAME(NULL,lm_context(native_arg_0)); {expr}; }})")
            } else {
                expr
            };
            pre += &format!("{} {name}={}; ", v.ty.c(), expr);
            v.code = name;
        }
        // Explicit allocator contexts select the arena only after evaluating
        // all arguments in the caller. The cleanup guard restores it even
        // if a native operation suspends or propagation returns early.
        if matches!(
            op,
            "array"
                | "shared_new"
                | "shared_copy"
                | "new"
                | "box"
                | "move"
                | "parallel"
                | "thread_start"
                | "spawn"
                | "group_spawn"
                | "task_then"
                | "task_catch"
                | "group_all"
                | "task_outcome"
                | "task_pending"
                | "bytes"
        ) {
            if !args.first().is_some_and(|v| v.ty.is("Context")) {
                return Err("Allocation requires a Context argument".into());
            }
            let target = args.remove(0);
            pre += &format!("LM_FRAME(NULL,lm_context({})); ", target.code);
        }
        if matches!(
            op,
            "parallel"
                | "thread_start"
                | "spawn"
                | "group_spawn"
                | "task_then"
                | "task_catch"
                | "box"
        ) {
            for v in &args {
                pre += &self.hold(&v.ty, "lm_destination()", &v.code)?;
            }
        }
        let (instance, arity) = match op {
            "volatile_clear" | "raise" | "spawn" | "array" | "box" | "recover" | "delete"
            | "move" => (false, 1),
            "shared_new" => (false, 1),
            "shared_read" | "shared_copy" | "atomic_ref_read" => (true, 0),
            "new" | "task_pending" => (false, 0),
            "task_resolve" | "task_reject" => (false, 2),
            "address" | "empty" | "valid" | "read" | "lock" | "unlock" | "bytes" => (true, 0),
            "task_outcome" | "group_all" => (true, 0),
            "group_spawn" => (true, 1),
            "parallel" => (false, 2),
            "thread_start" if matches!(args.len(), 1 | 2) => (false, args.len()),
            "channel_receive" | "channel_wait_receive" => (true, 0),
            "get" | "equal" | "write" | "task_then" | "task_catch" => (true, 1),
            "set" => (true, 2),
            _ => return Err(format!("Unknown intrinsic {op}")),
        };
        if args.len() != arity || receiver.is_some() != instance {
            return Err(format!("Invalid signature for intrinsic {op}"));
        }
        let elem = || {
            result
                .1
                .first()
                .ok_or_else(|| format!("Missing element type for {op}"))
        };
        let code = match op {
            // Snapshot descriptors are never copied into foreign ledgers.
            // Only the checked bytes enter the shared region.
            "shared_new" => {
                let v = &args[0];
                if !result.is("SharedRef") || elem()? != &v.ty {
                    return Err("Expected SharedRef[T] for the supplied value".into());
                }
                let data = &v.code;
                if v.ty.is("string") {
                    format!("lm_shared_new({data}.data,{data}.length,1)")
                } else if v.ty.is("Array") {
                    let c = v.ty.1[0].c();
                    format!("lm_shared_new({data}.data,{data}.length,sizeof({c}))")
                } else {
                    format!("lm_shared_new(&{data},1,sizeof({data}))")
                }
            }
            "shared_read" | "shared_copy" | "atomic_ref_read" => {
                let owner = &receiver.as_ref().unwrap().ty;
                let atomic = op == "atomic_ref_read";
                let kind = if atomic { "AtomicRef" } else { "SharedRef" };
                if !owner.is(kind) || owner.1.first() != Some(&result) {
                    return Err(format!("{kind} read must return its payload type"));
                }
                if atomic && (result.is("string") || result.is("Array")) {
                    return Err("Use load(ctx).deref(ctx) to read shared text or arrays".into());
                }
                if op == "shared_read" && (result.is("string") || result.is("Array")) {
                    return Err("Use deref(ctx) to copy shared text or array storage into the current loop".into());
                }
                if result.is("string") {
                    format!("lm_shared_text({r})")
                } else if result.is("Array") {
                    format!("lm_shared_array({r},sizeof({}))", result.1[0].c())
                } else {
                    let c = result.c();
                    let read = if atomic { "lm_atomic_ref_read" } else { "lm_shared_read" };
                    format!("({{ {c} snapshot; {read}({r},&snapshot,sizeof(snapshot)); snapshot; }})")
                }
            }
            // Lower erasure to observable stores, even under LTO. No runtime
            // symbol or platform-specific inline assembly is required.
            "volatile_clear" => {
                let ty = &args[0].ty;
                if !ty.is("Array") || ty.1.len()!=1 || !ty.1[0].integer() || !result.is("void") {
                    return Err("Expected an integer array for volatile_clear".into());
                }
                format!("({{ lmk_Array a={}; volatile unsigned char *p=a.data; for(size_t i=0;i<a.length*a.width;i++)p[i]=0; (void)0; }})",args[0].code)
            }
            "raise"=>format!("lm_raise({0}.f_rawMessage,{0}.f_rawStackTrace,{0}.f_rawCode)",args[0].code),
            "spawn" | "group_spawn" => self.spawn_adapter(&args[0], elem()?,(op=="group_spawn").then_some(r))?,
            "parallel" => self.worker_adapter(&args[0],&args[1],elem()?)?,
            "thread_start" => self.thread_adapter(&args[0], args.get(1), elem()?)?,
            "channel_receive" | "channel_wait_receive" =>format!("({{ {} received={{0}}; if(lm_{op}(&{r},&received.data.v_Some.p0))received.tag=1; received; }})",result.c()),
            "group_all" => {
                let element=elem()?.1.first().ok_or("Missing group element type")?;
                format!("lm_group_all({r},sizeof({}))",element.c())
            }
            "task_pending" => {
                // The runtime stores opaque bytes. Use the same concrete
                // layout for a manually produced result as for typed await.
                let payload = elem()?;
                if !result.is("Task") || payload.is("void") || payload.is("Never") {
                    return Err("Expected a Task with a storable result type".into());
                }
                // Every await copies the payload. A by-value destructor
                // would run once per waiter for the same owned resource.
                if self.semantics().needs_drop(payload)? {
                    return Err("A shared task result cannot own a Droppable value. Use Ref[T] instead".into());
                }
                self.register(payload)?;
                format!("lm_task_pending(sizeof({}))", payload.c())
            }
            "task_resolve" => {
                let target = &args[0];
                let value = &args[1];
                if !target.ty.is("Task") || target.ty.1.first() != Some(&value.ty) {
                    return Err("Task completion requires its declared result type".into());
                }
                // Retain nested references in the result arena before waking
                // observers. No suspension is possible between the state check
                // and publication, so a losing attempt retains nothing.
                let hold = self.hold(&value.ty, "lm_region_of(native_arg_0)", &value.code)?;
                format!("({{ bool settled=false; if (!lm_task_completed(&native_arg_0)) {{ {hold} settled=lm_task_resolve(native_arg_0,&native_arg_1,sizeof(native_arg_1)); }} settled; }})")
            }
            "task_reject" => {
                if !args[0].ty.is("Task") || !args[1].ty.is("Error") {
                    return Err("Task failure requires a task and an Error".into());
                }
                "lm_task_reject(native_arg_0,native_arg_1.f_rawMessage,native_arg_1.f_rawStackTrace,native_arg_1.f_rawCode)".into()
            }
            "task_outcome" => {
                // Only the generated translation unit knows variant padding,
                // marker bytes and the concrete payload's alignment.
                let outcome = elem()?;
                let ty = outcome.c();
                let input = outcome.1.first().ok_or("Missing outcome payload")?.c();
                let adapter = format!("lm_pack_{}", outcome.key());
                if self.seen.insert(adapter.clone()) {
                    self.body += &format!(
                        "static void {adapter}(void *out, lm_AwaitStatus status, const void *input, const lmk_LandmarkError *error) {{
                            {ty} value={{0}};
                            if (status==LM_AWAIT_READY) value.data.v_Completed.p0=*({input} const *)input;
                            else if (status==LM_AWAIT_FAILED) {{
                                value.tag=2;
                                value.data.v_Failed.p0.f_rawMessage=error->message;
                                value.data.v_Failed.p0.f_rawStackTrace=error->reason;
                                value.data.v_Failed.p0.f_rawCode=error->code;
                            }} else value.tag=1;
                            *({ty} *)out=value;
                        }}\n"
                    );
                }
                format!("lm_task_observe({r},{adapter},sizeof({ty}))")
            }
            "task_then" => {
                let output = elem()?;
                let callback = &args[0];
                let callback_type = callback.ty.c();
                let input = receiver
                    .as_ref()
                    .unwrap()
                    .ty
                    .1
                    .first()
                    .cloned()
                    .unwrap_or_else(|| Ty::simple("void"));
                let input_c = input.c();
                let output_c = output.c();
                let adapter = format!("lm_task_success_{}", callback.ty.key());
                if self.seen.insert(adapter.clone()) {
                    self.body += &format!(
                        "static void {adapter}(void *raw,const void *input,void *out) {{ {callback_type} job=*({callback_type} *)raw; {input_c} value=*({input_c} const *)input; *({output_c} *)out=job.call(job.env,value); }}\n"
                    );
                }
                format!("({{ {callback_type} *job=lm_new_block(sizeof(*job)); *job={}; if(!job->call) lm_fail(\"Unassigned task callback\"); lm_task_then({r},{adapter},job,sizeof({output_c})); }})", callback.code)
            }
            "task_catch" => {
                let output = elem()?;
                let callback = &args[0];
                let callback_type = callback.ty.c();
                let error_type = callback
                    .ty
                    .1
                    .first()
                    .cloned()
                    .unwrap_or_else(|| Ty::simple("Error"));
                let error_c = error_type.c();
                let output_c = output.c();
                let adapter = format!("lm_task_catch_{}", callback.ty.key());
                if self.seen.insert(adapter.clone()) {
                    self.body += &format!(
                        "static void {adapter}(void *raw,const lmk_LandmarkError *error,void *out) {{ {callback_type} job=*({callback_type} *)raw; {error_c} value={{.f_rawMessage=error->message,.f_rawStackTrace=error->reason,.f_rawCode=error->code}}; *({output_c} *)out=job.call(job.env,value); }}\n"
                    );
                }
                format!("({{ {callback_type} *job=lm_new_block(sizeof(*job)); *job={}; if(!job->call) lm_fail(\"Unassigned task callback\"); lm_task_catch({r},{adapter},job,sizeof({output_c})); }})", callback.code)
            }
            "array" => format!("lm_array(NULL,{},sizeof({}))", args[0].code, elem()?.c()),
            "new" | "box" => {
                let t = elem()?;
                let c = t.c();
                let tag = self.register(t)?;
                let v = args
                    .first()
                    .map(|x| x.code.clone())
                    .unwrap_or_else(|| format!("({c}){{0}}"));
                if let Some(drop)=self.drop_helper(t)?{
                    format!("({{ {c} initial={v}; ({c} *)lm_box_owned(&initial,sizeof({c}),{tag},{drop}); }})")
                }else{
                    format!("({{ {c} initial={v}; ({c} *)lm_box(&initial,sizeof({c}),{tag}); }})")
                }
            }
            "recover" => format!("lm_recover({},{})", args[0].code, self.register(elem()?)?),
            "delete" => format!("lm_delete({})", args[0].code),
            "move" => {
                let c=elem()?.c();
                let hold=self.hold(elem()?,"lm_destination()","(*moved)")?;
                format!("({{ {c} *moved=lm_move({},lm_destination()); {hold} moved; }})",args[0].code)
            },
            "address" => format!("((void*)({r}))"),
            "empty" => format!("(({r})==NULL)"),
            "valid" => format!("lm_valid({r},sizeof(*({r})))"),
            "read" => {
                let c = result.c();
                self.semantics().require_copyable(elem()?, "Ref.deref")?;
                let elem = elem()?.c();
                if !result.is("Option") || receiver.as_ref().unwrap().ty.1 != result.1 {
                    return Err("Ref[T].deref() must return Option[T]".into());
                }
                format!(
                    "({{ {elem} *ptr={r}; lm_valid(ptr,sizeof(*ptr)) ? ({c}){{.tag=1,.data.v_Some.p0=*ptr}} : ({c}){{.tag=0}}; }})"
                )
            }
            "write" => {
                let c = args[0].ty.c();
                let value = &args[0].code;
                let hold=self.hold(&args[0].ty,"lm_region_of(ptr)","replacement")?;
                let destroy=self.drop_helper(&args[0].ty)?.map(|f|format!("{f}(ptr); ")).unwrap_or_default();
                format!(
                    r#"({{ {c} *ptr={r}; {c} replacement={value}; if(!lm_writable(ptr,sizeof(*ptr))) lm_fail("Invalid reference write"); {hold}{destroy}(void)(*ptr=replacement); }})"#
                )
            }
            "lock" | "unlock" => format!("lm_{op}({r})"),
            "get" | "set" => {
                let elem = receiver
                    .as_ref()
                    .unwrap()
                    .ty
                    .1
                    .first()
                    .ok_or("Missing array element type")?
                    .c();
                let index = &args[0].code;
                let access = format!("(*({elem}*)lm_at(arr,index,sizeof({elem})))");
                let body = if op == "set" {
                    let hold=self.hold(&args[1].ty,"lm_region_of(arr.data)","item")?;
                    format!("{elem} item={}; {hold}(void)({access}=item)", args[1].code)
                } else {
                    access
                };
                format!("({{ lmk_Array arr={r}; int64_t index={index}; {body}; }})")
            }
            "bytes" => format!(
                "({{ lmk_String str={r}; lm_array(str.data,str.length,sizeof(uint8_t)); }})"
            ),
            "equal" => format!(
                "({{ lmk_String lhs={r}; lmk_String rhs={}; lm_equal(lhs,rhs); }})",
                args[0].code
            ),
            _ => unreachable!(),
        };
        Ok(Value::new(result, format!("({{ {pre}{code}; }})")))
    }
}

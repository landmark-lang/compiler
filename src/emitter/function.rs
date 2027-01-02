//! Function specialization, lexical storage and structured control flow.

use super::*;
/// Resolved callable signature. The receiver has a separate ABI slot and
/// does not contribute to the explicit argument count.
#[derive(Clone)]
pub(super) struct Signature {
    pub name: String,
    pub params: Vec<Ty>,
    pub result: Ty,
    pub receiver: bool,
    pub mutable: bool,
}

impl Scope {
    /// Unwind the lexical path that reached this suspension. The return value
    /// is an ABI placeholder only. Every caller checks the task before using it.
    pub(super) fn checkpoint(&self) -> String {
        if self.freestanding {
            return String::new();
        }
        // Reuse task identity only. Cancellation, cleanup depth and error
        // state are mutable across calls and must be tested on every path.
        let (failure, unwind) = if self.direct_task && !self.allow_unsafe {
            ("lm_failure_on(frame.task)", "lm_unwinding_on(frame.task)")
        } else {
            ("lm_failure_pending()", "lm_task_unwinding()")
        };
        let mut code = self
            .recover
            .as_ref()
            .map(|label| format!("if({failure}) goto {label}; "))
            .unwrap_or_default();
        if self.in_cleanup {
            return code + &format!("if ({unwind}) goto cleanup_done; ");
        }
        code += &format!("if ({unwind}) {{ ");
        for (_, cleanup) in self.deferred.iter().rev() {
            code += cleanup;
        }
        if self.inferred_return.is_some() {
            // A call can fail before the first return establishes the C ABI.
            // Jump to a typed epilogue emitted once that type is known.
            code += "goto lm_callback_unwind; } ";
        } else if self.result.0.is_empty() || self.result.c() == "void" {
            code += "return; } ";
        } else {
            code += &format!("return ({}){{0}}; }} ", self.result.c());
        }
        code
    }

    /// A normal scope exit may itself suspend or fail during cleanup. In
    /// that case propagate only through the still-active outer scopes.
    fn finish_scope(&self, start: usize) -> String {
        if start == self.deferred.len() {
            return String::new();
        }
        let mut code = String::new();
        for (_, cleanup) in self.deferred[start..].iter().rev() {
            code += cleanup;
        }
        let mut parent = self.clone();
        parent.deferred.truncate(start);
        code + &parent.checkpoint()
    }

    /// A helper or callback may suspend arbitrarily deep in its call tree.
    /// Test immediately, even within a larger expression or a return operand.
    pub(super) fn checked_call(&self, result: &Ty, call: String) -> String {
        let check = self.checkpoint();
        if result.c() == "void" {
            format!("{call}; {check} (void)0;")
        } else {
            format!("{} call_result={call}; {check} call_result;", result.c())
        }
    }
}

impl Generator<'_> {
    /// Resolve parameters, receiver permissions, result and linkage name.
    /// Native bindings keep the runtime symbol. Exports use a stable public name.
    pub(super) fn signature(&self, id: NodeId, sub: &Sub) -> Res<Signature> {
        let n = self.node(id);
        let crate::semantic::calls::Signature {
            params,
            result,
            receiver,
            mutable,
        } = self.semantics().signature(id, sub)?;
        let name = if let Some(native) = attr(n, "native") {
            native.to_string()
        } else if n.flags & FLAG_EXTERNAL != 0 {
            return Err(error(n, "Foreign functions require a checked C bridge"));
        } else if n.flags & FLAG_EXPORTED != 0 && self.symbols.export_scope(n).is_none() {
            format!("lm_export_{}", n.id)
        } else {
            format!(
                "lm_fn_{id}_{}{}",
                n.id,
                sub.values()
                    .map(|v| format!("_{}", v.key()))
                    .collect::<String>()
            )
        };
        Ok(Signature {
            name,
            params,
            result,
            receiver,
            mutable,
        })
    }
    /// Recognize a single return without interpreting any user expressions.
    /// Only an exact field read can borrow the receiver's existing storage.
    fn returned_expression(&self, f: &LmkFunction) -> Option<NodeId> {
        let [stmt] = f.children.children.as_slice() else {
            return None;
        };
        self.node(*stmt)
            .as_directive()
            .filter(|d| d.kind == DirectiveKind::Return)?
            .arg1
    }

    /// A field getter produces a value, never a writable place. Restrict
    /// descriptor projections to immutable, parameterless methods. Returning
    /// a field cannot create storage in the omitted frame. A later escape
    /// (return, store or capture) still uses the caller's normal barriers.
    pub(super) fn getter_field(
        &self,
        f: &LmkFunction,
        sig: &Signature,
        owner: &Ty,
    ) -> Option<String> {
        if !sig.receiver
            || sig.mutable
            || f.params.len() != 1
            || !(sig.result.integer()
                || sig.result.float()
                || matches!(sig.result.0.as_str(), "boolean" | "string" | "Array"))
        {
            return None;
        }
        let field = self
            .node(self.returned_expression(f)?)
            .as_property_reference()?;
        let base = self.node(field.head?);
        let key = self.node(field.value?);
        if field.is_static
            || base.as_identifier().is_none()
            || base.id != "this"
            || key.as_identifier().is_none()
        {
            return None;
        }
        self.fields(owner)
            .ok()?
            .into_iter()
            .find(|(name, ty)| name == &key.id && ty == &sig.result)
            .map(|(name, _)| name)
    }

    /// Scalar identity functions have no storage to retain. Keep validating
    /// explicit context parameters even when the result is a scalar.
    fn simple_projection(&self, f: &LmkFunction, sig: &Signature, sub: &Sub) -> bool {
        if sub
            .get("Self")
            .is_some_and(|owner| self.getter_field(f, sig, owner).is_some())
        {
            return true;
        }
        if !(sig.result.integer() || sig.result.float() || sig.result.is("boolean"))
            || sig.params.iter().any(|t| t.is("Context"))
        {
            return false;
        }
        let Some(expr) = self.returned_expression(f).map(|id| self.node(id)) else {
            return false;
        };
        expr.as_identifier().is_some()
            && f.params
                .iter()
                .skip(sig.receiver as usize)
                .zip(&sig.params)
                .any(|(&p, ty)| self.node(p).id == expr.id && ty == &sig.result)
    }

    /// Emit a function for a concrete set of types and compiler-known arguments.
    ///
    /// Reserve its symbol before lowering the body so recursive calls reuse the
    /// same declaration. Known parameters enter the scope as constants and take
    /// no argument slots. A closure receives its captured environment first.
    pub(super) fn specialize(
        &mut self,
        id: NodeId,
        sub: Sub,
        capture: Option<&Scope>,
        known: &BTreeMap<NodeId, Constant>,
    ) -> Res<Signature> {
        self.specialize_mode(id, sub, capture, known, false)
    }

    /// Isolated workers never share the ordinary specialization's bindings
    /// or its address-taken local cells, even for an identical signature.
    pub(super) fn specialize_mode(
        &mut self,
        id: NodeId,
        sub: Sub,
        capture: Option<&Scope>,
        known: &BTreeMap<NodeId, Constant>,
        worker: bool,
    ) -> Res<Signature> {
        let n = self.node(id);
        let f = n.as_function().unwrap();
        let mut sig = self.signature(id, &sub).map_err(|e| error(n, e))?;
        if !known.is_empty() {
            let next = self.specializations.len();
            // A cache hit never spends another specialization, including
            // when a previous call has used the last available entry.
            let key = match self.specializations.entry((id, format!("{known:?}"))) {
                std::collections::hash_map::Entry::Occupied(entry) => *entry.get(),
                std::collections::hash_map::Entry::Vacant(entry) => {
                    if next >= SPECIALIZATION_LIMIT {
                        return Err(error(n, "Specialization quota exceeded"));
                    }
                    *entry.insert(next)
                }
            };
            sig.name += &format!("_ct_{key}");
        }
        if worker {
            sig.name = format!("lm_isolated_{id}");
        }
        let name = &sig.name;
        if let Some(result) = self.callback_results.get(name) {
            sig.result = result.clone();
        }
        if name.len() > 4096 {
            return Err(error(n, "Unbounded generic function expansion"));
        }
        if !self.seen.insert(name.clone())
            || attr(n, "native").is_some()
            || attr(n, "intrinsic").is_some()
        {
            return Ok(sig);
        }
        if n.flags & FLAG_NATIVE != 0 {
            return Err(error(n, "Function has no implementation"));
        }
        let mut scope = Scope {
            vars: if worker {
                BTreeMap::new()
            } else {
                self.module_vars(n.context.unwrap())
            },
            worker,
            allow_unsafe: n.flags & FLAG_UNSAFE != 0,
            ns: n.context.unwrap(),
            result: sig.result.clone(),
            callback: capture.is_some(),
            inferred_return: (capture.is_some()
                && sig.result.is("void")
                && !sub.contains_key(&format!("$return{id}")))
            .then(Default::default),
            sub,
            ..Scope::default()
        };
        let mut args = vec![];
        // A leaf export returning a C argument can still be linked without
        // pulling a runtime into the embedding process. It has no safe point.
        let leaf_export = !self.app
            && n.flags & FLAG_EXPORTED != 0
            && f.children.children.iter().all(|&stmt| {
                self.node(stmt).as_directive().is_some_and(|d| {
                    d.kind == DirectiveKind::Return
                        && d.arg1.is_none_or(|i| {
                            matches!(
                                self.node(i).value,
                                AstValue::Identifier(_) | AstValue::Literal(_)
                            )
                        })
                })
            });
        scope.freestanding = self.freestanding;
        scope.entry = self.freestanding && n.id == "main" && !sig.receiver;
        let projection = self.level >= 2
            && !worker
            && !self.freestanding
            && capture.is_none()
            && known.is_empty()
            && n.flags & (FLAG_UNSAFE | FLAG_EXPORTED) == 0
            && self.simple_projection(f, &sig, &scope.sub);
        scope.trace = !leaf_export && !projection && !self.freestanding;
        scope.standalone = !scope.trace || worker;
        scope.direct_task = self.level >= 2 && scope.trace && !worker && !scope.allow_unsafe;
        scope.receiver = sig.receiver;
        let mut setup = if !scope.trace {
            String::new()
        } else {
            let file = std::path::Path::new(&n.source)
                .file_name()
                .and_then(|s| s.to_str())
                .unwrap_or(&n.source);
            let function = if n.id.is_empty() { "<callback>" } else { &n.id };
            format!(
                "lm_stack_probe(); LM_TRACE({},{},{},{});\n",
                quote(function),
                quote(file),
                n.line,
                n.column
            )
        };
        if !scope.standalone {
            let receiver = if sig.receiver { "self" } else { "NULL" };
            let target = f
                .params
                .iter()
                .skip(sig.receiver as usize)
                .zip(&sig.params)
                .find(|(_, t)| t.is("Context"))
                .map(|(pid, _)| format!("lm_context(a_{pid})"))
                .unwrap_or_else(|| "NULL".into());
            if scope.direct_task {
                setup += &format!("LM_FRAME_ON(frame.task,{receiver},{target});\n");
            } else {
                setup += &format!("LM_FRAME({receiver},{target});\n");
            }
            if sig.receiver {
                // Preserve the owner of by-value receivers when a method
                // calls another method on itself or on an embedded field.
                setup += "lm_frame.extent=sizeof(*self);\n";
            }
        }
        if let Some(outer) = capture {
            args.push("void *capture".into());
            let mut layout = String::from("unsigned char marker; ");
            setup += "(void)capture;\n";
            for (key, val) in &outer.vars {
                layout += &format!("{} f_{key}; ", val.ty.c());
                let mut v = val.clone();
                v.owner_flag = None;
                v.storage = Some("lm_region_of(capture)".into());
                v.code = format!("((struct cap_{name}*)capture)->f_{key}");
                scope.vars.insert(key.clone(), v);
            }
            self.definitions += &format!("struct cap_{name} {{ {layout} }};\n");
        }
        if sig.receiver {
            let t = scope.sub["Self"].clone();
            self.register(&t)?;
            args.push(format!("{} *self", t.c()));
            let mut this = Value::new(t, "(*self)").place(sig.mutable);
            this.storage = Some("lm_object()".into());
            this.constant = known.get(&f.params[0]).cloned();
            scope.vars.insert("this".into(), this);
        }
        for (&pid, t) in f.params.iter().skip(sig.receiver as usize).zip(&sig.params) {
            let p = self.node(pid);
            if let Some(facts) = self.facts.as_mut() {
                facts.types.entry(pid).or_default().insert(t.clone());
            }
            self.register(t)?;
            if let Some(c) = known.get(&pid) {
                let v = self.convert(self.constant(c.clone()), t, false)?;
                scope.vars.insert(p.id.clone(), v);
                scope.comptime.insert(p.id.clone());
                continue;
            }
            let c = t.c();
            args.push(format!("{c} a_{pid}"));
            setup += &format!("(void)a_{pid};\n");

            let code = if !worker && !self.freestanding && self.symbols.addressed.contains(&pid) {
                let tag = self.register(t)?;
                let writable = p.flags & FLAG_MUTABLE != 0;
                setup += &format!(
                    "{c} *cell_{pid} = lm_cell(sizeof({c}),{tag},{writable}); *cell_{pid}=a_{pid};\n"
                );
                setup += &self.hold(t, "lm_destination()", &format!("a_{pid}"))?;
                format!("(*cell_{pid})")
            } else {
                format!("a_{pid}")
            };
            scope.vars.insert(
                p.id.clone(),
                Value::new(t.clone(), code).place(p.flags & FLAG_MUTABLE != 0),
            );
        }
        // Lower exactly once. The return sites establish an unannotated
        // callback's ABI before its prototype and capture adapter are emitted.
        let (mut body, returns) = self.block(&mut scope, &f.children)?;
        if let Some(slot) = scope.inferred_return {
            sig.result = slot.get().cloned().unwrap_or_else(|| Ty::simple("void"));
            self.callback_results
                .insert(name.clone(), sig.result.clone());
            if body.contains("goto lm_callback_unwind;") {
                body += "\nlm_callback_unwind: ";
                if sig.result.c() == "void" {
                    body += "return;\n";
                } else {
                    body += &format!("return ({}){{0}};\n", sig.result.c());
                }
            }
        }
        self.register(&sig.result)?;
        if args.is_empty() {
            args.push("void".into());
        }
        let storage =
            if projection || self.level >= 3 && n.flags & (FLAG_EXPORTED | FLAG_UNSAFE) == 0 {
                "static inline "
            } else {
                ""
            };
        let decl = format!("{storage}{} {name}({})", sig.result.c(), args.join(", "));
        self.prototypes += &format!("{decl};\n");
        if !sig.result.is("void") && !returns {
            return Err(error(n, "Missing return on a reachable path"));
        }
        self.body += &format!("{decl} {{\n{setup}{body}}}\n");
        Ok(sig)
    }

    /// Adapt a named function to the callback ABI. The adapter accepts the
    /// environment slot even when there are no captured values.
    pub(super) fn function_value(
        &mut self,
        s: &Scope,
        name: &str,
        expected: Option<&Ty>,
    ) -> Res<Value> {
        let mut options = vec![];
        let mut unsafe_candidate = false;
        for id in self.symbols.free_functions(self.a, s.ns, name) {
            let n = self.node(id);
            if s.access().check(&self.symbols, n, "").is_err() {
                continue;
            }
            // Permission belongs to a call site. Erasing an unsafe signature
            // into an ordinary function value would let it escape that scope.
            if n.flags & (FLAG_UNSAFE | FLAG_EXTERNAL) != 0 {
                unsafe_candidate = true;
                continue;
            }
            if n.flags & FLAG_COMPTIME != 0 {
                continue;
            }
            let sub = if n.as_function().unwrap().generic_template.is_some() {
                let Some(target) = expected.filter(|t| t.is("fn")) else {
                    continue;
                };
                let Ok(sub) = self.semantics().named_callback(id, &s.access(), target) else {
                    continue;
                };
                sub
            } else {
                Sub::new()
            };
            let sig = self.signature(id, &sub)?;
            let mut params = sig.params;
            params.push(sig.result);
            let ty = Ty("fn".into(), params);
            if expected.is_none_or(|e| e.accepts_shape(&ty)) {
                options.push((id, ty, sub));
            }
        }
        let [(id, ty, sub)] = options.as_slice() else {
            if options.is_empty() && unsafe_candidate {
                return Err(format!(
                    "Cannot use unsafe function {name} as an ordinary callback"
                ));
            }
            return Err(format!("Unknown identifier or ambiguous function {name}"));
        };
        let sig = self.specialize(*id, sub.clone(), None, &BTreeMap::new())?;
        self.register(ty)?;
        // Dedicated thread entry points refer to a non-generic adapter by ID.
        let wrapper = if sub.is_empty() {
            format!("lm_adapter_{id}")
        } else {
            format!("lm_adapter_{id}_{}", ty.key())
        };
        if self.seen.insert(wrapper.clone()) {
            let mut args = String::new();
            let mut values = vec![];
            for (i, t) in sig.params.iter().enumerate() {
                args += &format!(",{} p{i}", t.c());
                values.push(format!("p{i}"));
            }
            let decl = format!("{} {wrapper}(void *context{args})", sig.result.c());
            self.prototypes += &format!("{decl};\n");
            let ret = if sig.result.is("void") { "" } else { "return " };
            // When a native allocator is passed as a callback its adapter
            // must install exactly the same destination as a direct call.
            let mut enter = String::new();
            if attr(self.node(*id), "native").is_some()
                && sig.params.first().is_some_and(|p| p.is("Context"))
            {
                values.remove(0);
                enter = "LM_FRAME(NULL,lm_context(p0));".into();
            }
            self.body += &format!(
                "{decl} {{(void)context; {enter}{ret}{}({});}}\n",
                sig.name,
                values.join(", ")
            );
        }
        let mut value = Value::new(ty.clone(), format!("({}){{NULL,{wrapper}}}", ty.c()));
        // Worker adapters require a concrete, independently checkable declaration.
        if sub.is_empty() {
            value.named = Some(*id);
        }
        Ok(value)
    }

    /// Allocate a capture record and snapshot visible bindings. The record
    /// must outlive the creating C stack frame because the callback can escape.
    pub(super) fn closure(&mut self, s: &Scope, id: NodeId, expected: Option<&Ty>) -> Res<Value> {
        let names = self.semantics().capture_names(id);
        let mut outer = s.clone();
        outer.vars.retain(|key, _| names.contains(key.as_str()));
        let sub = self.semantics().callback_sub(id, &s.sub, expected)?;
        let sig = self.specialize(id, sub, Some(&outer), &BTreeMap::new())?;
        let mut args = sig.params;
        args.push(sig.result);
        let ty = Ty("fn".into(), args);
        self.register(&ty)?;
        let name = sig.name;
        let mut fields = String::new();
        if outer.vars.is_empty() {
            return Ok(Value::new(
                ty.clone(),
                format!("({}){{NULL,{name}}}", ty.c()),
            ));
        }
        for (key, v) in &outer.vars {
            fields += &format!("cap->f_{key}={}; ", v.code);
            fields += &self.hold(&v.ty, "lm_destination()", &format!("cap->f_{key}"))?;
        }
        let mut value=Value::new(ty.clone(),format!(
            "({{struct cap_{name} *cap=lm_new_block(sizeof(*cap)); {fields}({}){{cap,{name}}};}})",ty.c()));
        value.inline_capture = true;
        Ok(value)
    }
    /// A local callback without a declared signature may use its first
    /// direct invocation in this block. Inspect syntax only, never run or
    /// lower a future argument. Stop at shadowing and nested lexical scopes.
    fn local_callback_shape(&self, s: &Scope, name: &str, later: &[NodeId]) -> Option<Ty> {
        let mut known = s
            .vars
            .iter()
            .map(|(k, v)| (k.as_str(), v.ty.clone()))
            .collect::<HashMap<_, _>>();
        for &stmt in later {
            let n = self.node(stmt);
            let mut work = vec![stmt];
            while let Some(id) = work.pop() {
                let node = self.node(id);
                if let Some(call) = node.as_function_call() {
                    let args = self.args(call);
                    if node.id == name {
                        let mut inputs = args
                            .into_iter()
                            .map(|arg| self.simple_type(s, &known, arg).unwrap_or_default())
                            .collect::<Vec<_>>();
                        inputs.push(Ty::default());
                        return Some(Ty("fn".into(), inputs));
                    }
                    work.extend(args.into_iter().rev());
                } else if let Some(v) = node.as_variable() {
                    work.extend(v.initial_value);
                } else if let Some(d) = node.as_directive() {
                    if d.kind == DirectiveKind::Return {
                        work.extend(d.arg1);
                    }
                } else if let Some(e) = node.as_expression() {
                    work.extend(e.right);
                    work.extend(e.left);
                } else if let Some(r) = node.as_property_reference() {
                    if let Some(call) = r.value.and_then(|m| self.node(m).as_function_call()) {
                        work.extend(self.args(call).into_iter().rev());
                    }
                    work.extend(r.head);
                }
            }
            if let Some(v) = n.as_variable() {
                if n.id == name {
                    break;
                }
                let ty = v
                    .data_type
                    .as_ref()
                    .and_then(|d| self.ty(d, &s.sub).ok())
                    .or_else(|| {
                        v.initial_value
                            .and_then(|id| self.simple_type(s, &known, id))
                    });
                known.insert(&n.id, ty.unwrap_or_default());
            }
        }
        None
    }

    /// Restrict forward evidence to values with independently known types.
    fn simple_type(&self, s: &Scope, known: &HashMap<&str, Ty>, id: NodeId) -> Option<Ty> {
        let n = self.node(id);
        if n.as_identifier().is_some() {
            return known.get(n.id.as_str()).cloned();
        }
        if n.kind == AstKind::ContextLiteral {
            return Some(Ty::simple("Context"));
        }
        if let Some(o) = n.as_object_literal() {
            return self.ty(o.data_type.as_ref()?, &s.sub).ok();
        }
        optimizer::literal(n).ok().map(|v| v.ty())
    }

    /// Resolve the initializer in the old scope, then install the new binding.
    ///
    /// Compiler storage has no C declaration. Bindings used by `ref` need
    /// address-stable cells. Global declarations and their initialization
    /// statements are emitted separately to preserve dependency order.
    pub(super) fn local(
        &mut self,
        s: &mut Scope,
        id: NodeId,
        out: &mut String,
        later: &[NodeId],
    ) -> Res<()> {
        let n = self.node(id);
        let v = n.as_variable().unwrap();
        if n.flags & FLAG_LIFETIME != 0 {
            if self.freestanding {
                return Err("Freestanding has no lifetime allocator".into());
            }
            if s.worker {
                return Err("Worker isolation forbids lifetime creation".into());
            }
            let name = format!("region_{id}");
            *out += &format!("LM_LIFETIME({name});\n");
            s.vars.insert(
                n.id.clone(),
                Value::new(Ty::simple("Context"), name).place(false),
            );
            return Ok(());
        }
        let expected = v
            .data_type
            .as_ref()
            .map(|t| self.ty(t, &s.sub))
            .transpose()?;
        let init = if let Some(expr) = v.initial_value {
            let value = if n.flags & FLAG_COMPTIME != 0 {
                self.evaluate(s, expr)?
            } else {
                let inferred = if expected.is_none()
                    && self.node(expr).as_function().is_some_and(|f| {
                        f.params
                            .iter()
                            .any(|&p| self.node(p).as_variable().unwrap().data_type.is_none())
                    }) {
                    self.local_callback_shape(s, &n.id, later)
                } else {
                    None
                };
                self.expr(s, expr, expected.as_ref().or(inferred.as_ref()))?
            };
            if let Some(t) = &expected {
                self.convert(value, t, false)?
            } else {
                value
            }
        } else {
            let t = expected.ok_or("Missing variable type")?;
            if t.is("Context") {
                return Err("Context needs an explicit lifetime".into());
            }
            let zero = if t.is("Ref") || t.is("Task") {
                "NULL".to_string()
            } else {
                format!("({}){{0}}", t.c())
            };
            Value::new(t, zero)
        };
        if init.ty.is("void") || init.ty.is("Never") {
            return Err(error(n, "A variable needs a value"));
        }
        if let Some(facts) = self.facts.as_mut() {
            facts.types.entry(id).or_default().insert(init.ty.clone());
        }
        let tag = self.register(&init.ty)?;
        if n.flags & FLAG_COMPTIME != 0 {
            if init.constant.is_none() {
                return Err(error(n, "Expected a compile-time constant"));
            }
            let mut init = init;
            init.writable = n.flags & FLAG_MUTABLE != 0;
            s.vars.insert(n.id.clone(), init);
            s.comptime.insert(n.id.clone());
            return Ok(());
        }
        s.comptime.remove(&n.id);
        let c = init.ty.c();
        let mutable = n.flags & FLAG_MUTABLE != 0;
        let global = n
            .parent
            .and_then(|p| self.a.get(p))
            .is_some_and(|p| p.kind == AstKind::Namespace);
        if s.worker && !init.ty.transferable() {
            return Err("Worker local is not transferable".into());
        }
        // Globals need an arena address so even a method called from a
        // short-lived frame sees the static owner through __object.
        let addressed =
            !s.worker && !self.freestanding && (global || self.symbols.addressed.contains(&id));
        if global {
            let (name, star) = if addressed {
                (format!("cell_{id}"), "*")
            } else {
                (format!("v_{id}"), "")
            };
            // Each hosted loop initializes its own module bindings. A global
            // must never point at mutable storage owned by a different loop.
            let local = if self.freestanding {
                ""
            } else {
                "_Thread_local "
            };
            self.body += &format!("static {local}{c} {star}{name};\n");
        }
        let decl = if global {
            String::new()
        } else if addressed {
            format!("{c} *")
        } else {
            format!("{c} ")
        };
        let moved = init.transfer();
        let code = if addressed {
            *out += &format!(
                "{c} initial_{id}={};\n{decl}cell_{id} = lm_cell(sizeof({c}),{tag},{mutable});\n*cell_{id} = initial_{id};\n",
                moved
            );
            format!("(*cell_{id})")
        } else {
            *out += &format!("{decl}v_{id} = {};\n", moved);
            format!("v_{id}")
        };
        if addressed || global {
            *out += &self.hold(
                &init.ty,
                if global {
                    "__static"
                } else {
                    "lm_destination()"
                },
                &code,
            )?;
        }
        let mut v = Value::new(init.ty, code).place(mutable);
        if global {
            v.storage = Some("__static".into());
        }
        if !mutable {
            v.constant = init.constant;
            if !s.allow_unsafe
                && v.constant.is_none()
                && (v.ty.integer() || v.ty.float() || v.ty.is("boolean") || v.ty.is("string"))
            {
                // Infer known immutable expressions independently of -O. Do not
                // execute a runtime call merely to populate an optimization hint.
                if let Some(expr) = n
                    .as_variable()
                    .unwrap()
                    .initial_value
                    .filter(|&e| optimizer::pure_expression(self.a, e))
                {
                    let vars = s
                        .vars
                        .iter()
                        .filter_map(|(key, v)| v.constant.clone().map(|c| (key.clone(), c)))
                        .collect();
                    v.constant = optimizer::evaluate(
                        self.a,
                        &self.symbols,
                        s.access(),
                        s.sub.clone(),
                        vars,
                        expr,
                    )
                    .ok();
                }
            }
        }
        self.own_binding(s, id, &mut v, global, out)?;
        s.vars.insert(n.id.clone(), v);
        Ok(())
    }
    /// Lower statements in order. Return true for a terminating path.
    /// Deferred expressions run in
    /// reverse order when control crosses their enclosing scope.
    fn block(&mut self, s: &mut Scope, block: &LmkBlock) -> Res<(String, bool)> {
        let mut out = String::new();
        let start = s.deferred.len();
        let mut returns = false;
        for (index, &id) in block.children.iter().enumerate() {
            let n = self.node(id);
            if returns {
                break;
            }
            match self.statement(s, id, &block.children[index + 1..]) {
                Ok((code, ret)) => {
                    out += &code;
                    returns = ret;
                }
                Err(message) => {
                    // Builds still fail on the first invalid statement.
                    // A check can recover at the next statement boundary.
                    // Do not invent a second missing-return error when the
                    // return expression itself failed to type check.
                    let Some(facts) = self.facts.as_mut() else {
                        return Err(message);
                    };
                    facts.errors.push(error(n, message));
                    returns = n
                        .as_directive()
                        .is_some_and(|d| d.kind == DirectiveKind::Return);
                }
            }
        }
        if !returns {
            out += &s.finish_scope(start);
        }
        Ok((out, returns))
    }
    /// Check one statement and return its code and control-flow effect.
    /// The caller owns the enclosing block's deferred cleanup boundary.
    fn statement(&mut self, s: &mut Scope, id: NodeId, later: &[NodeId]) -> Res<(String, bool)> {
        let mut out = String::new();
        let mut returns = false;
        let n = self.node(id);
        if n.kind == AstKind::UnsafeBlock {
            // Reuse the lexical scope machinery for locals, defers, control
            // flow and staged assignments. Restore permission even on failure.
            let previous = s.allow_unsafe;
            s.allow_unsafe = true;
            let result = self.selected_block(s, n.as_block().unwrap());
            s.allow_unsafe = previous;
            return result;
        }
        if n.kind == AstKind::CompileTime {
            self.compile_block(s, id)?;
            return Ok((out, returns));
        }
        if let Some(e) = n.as_expression() {
            if matches!(
                e.operator,
                Some(
                    AstOp::InlineAssign
                        | AstOp::AssignConstruct
                        | AstOp::AssignAdd
                        | AstOp::AssignSubtract
                        | AstOp::AssignMultiply
                        | AstOp::AssignDivide
                        | AstOp::AssignRemainder
                )
            ) && e
                .left
                .is_some_and(|lhs| s.comptime.contains(&self.node(lhs).id))
            {
                self.compile_block(s, id)?;
                return Ok((out, returns));
            }
        }
        if s.trace {
            // Keep debugger locations independent of the checkout path.
            // LM_TRACE installed this frame on entry. Updating it directly
            // preserves source positions without a task lookup per statement.
            let file = std::path::Path::new(&n.source)
                .file_name()
                .and_then(|s| s.to_str())
                .unwrap_or(&n.source);
            out += &format!(
                "\n#line {} {}\nlm_trace_position(&frame,{},{});\n",
                n.line.max(1),
                quote(file),
                n.line,
                n.column
            );
        }
        match &n.value {
            AstValue::Assembly(assembly) => {
                out += &self.assembly(s, assembly).map_err(|e| error(n, e))?
            }
            AstValue::Variable(_) => self
                .local(s, id, &mut out, later)
                .map_err(|e| error(n, e))?,
            AstValue::Directive(d) => match d.kind {
                DirectiveKind::Return => {
                    if !s.callback && s.result.is("void") && d.arg1.is_some() {
                        return Err(error(n, "Void function cannot return a value"));
                    }
                    let hint = match &s.inferred_return {
                        Some(slot) => slot.get(),
                        None => Some(&s.result),
                    };
                    let value = d.arg1.map(|v| self.expr(s, v, hint)).transpose()?;
                    if let Some(x) = &value {
                        if x.ty.is("Never") {
                            out += &format!(
                                "(void)({}); lm_fail(\"Never function returned\");\n",
                                x.code
                            );
                            return Ok((out, true));
                        }
                    }
                    let result = if let Some(slot) = &s.inferred_return {
                        let ty = value
                            .as_ref()
                            .map_or_else(|| Ty::simple("void"), |x| x.ty.clone());
                        let chosen = slot.get_or_init(|| ty.clone());
                        if *chosen != ty {
                            return Err(error(
                                n,
                                format!(
                                    "Conflicting callback returns: {} and {}",
                                    chosen.label(),
                                    ty.label()
                                ),
                            ));
                        }
                        chosen
                    } else {
                        &s.result
                    };
                    if let Some(x) = value {
                        if result.is("void") {
                            if !x.ty.is("void") {
                                return Err(error(n, "Void function cannot return a value"));
                            }
                            out += &format!("(void)({});\n", x.code);
                        } else {
                            let x = self.convert(x, result, false).map_err(|e| error(n, e))?;
                            out += &format!("{} result_{id} = {};\n", result.c(), x.transfer());
                            if !s.standalone {
                                out +=
                                    &self.hold(result, "lm_caller()", &format!("result_{id}"))?;
                            }
                        }
                    } else if !result.is("void") {
                        return Err(error(n, "Missing return value"));
                    }
                    for (_, code) in s.deferred.iter().rev() {
                        out += code;
                    }
                    out += &if result.is("void") {
                        "return;\n".into()
                    } else {
                        format!("return result_{id};\n")
                    };
                    returns = true;
                }
                DirectiveKind::Break | DirectiveKind::Continue => {
                    if s.loops == 0 {
                        return Err(error(n, "Loop directive outside a loop"));
                    }
                    let start = s.deferred.partition_point(|(depth, _)| *depth < s.loops);
                    out += &s.finish_scope(start);
                    out += if d.kind == DirectiveKind::Break {
                        "break;\n"
                    } else {
                        "continue;\n"
                    };
                }
                DirectiveKind::Defer => {
                    if self.freestanding {
                        return Err(error(n, "Freestanding does not support deferred cleanup"));
                    }
                    if s.worker {
                        return Err(error(
                            n,
                            "Worker calculations cannot register deferred actions",
                        ));
                    }
                    // Never recursively expand the already registered defers
                    // into a cleanup expression. The runtime masks cancellation
                    // across suspensions until this expression finishes.
                    let mut cleanup = s.clone();
                    cleanup.deferred.clear();
                    cleanup.in_cleanup = true;
                    let x = self.expr(&cleanup, d.arg1.unwrap(), None)?;
                    s.deferred.push((s.loops, format!("{{ __label__ cleanup_done; lm_Cleanup previous=lm_cleanup_enter(); (void)({}); cleanup_done: lm_cleanup_exit(previous); }}\n", x.code)));
                }
                _ => return Err(error(n, "Unexpected directive")),
            },
            AstValue::Conditional(_) => {
                let (code, ret) = self.conditional(s, id)?;
                out += &code;
                returns |= ret;
            }
            _ => {
                let x = self.expr(s, id, None)?;
                if !x.place && !x.ty.is("void") && !x.ty.is("Never") {
                    if let Some(drop) = self.drop_helper(&x.ty)? {
                        out += &format!(
                            "{{ {} temporary={}; {drop}(&temporary); {} }}\n",
                            x.ty.c(),
                            x.code,
                            s.checkpoint()
                        );
                    } else {
                        out += &format!("(void)({});\n", x.code);
                    }
                } else {
                    out += &format!("(void)({});\n", x.code);
                }
                if x.ty.is("Never") {
                    // Recovery unwinds by a checked return. A native
                    // implementation which falls through has broken its
                    // contract, even if the surrounding function is void.
                    out += "lm_fail(\"Never function returned\");\n";
                    returns = true;
                }
            }
        }
        Ok((out, returns))
    }

    /// Lower only the selected arm and propagate assignments to existing
    /// compile-time variables without leaking its local declarations.
    fn selected_block(&mut self, s: &mut Scope, block: &LmkBlock) -> Res<(String, bool)> {
        // Lexical declarations stay local. Assignments to outer compiler storage
        // must survive selection of a compile-time branch.
        let mut child = s.clone();
        let (code, returns) = self.block(&mut child, block)?;
        for key in &s.comptime {
            if !block
                .children
                .iter()
                .any(|&i| self.node(i).as_variable().is_some() && &self.node(i).id == key)
            {
                s.vars.insert(key.clone(), child.vars[key].clone());
            }
        }
        Ok((format!("{{\n{code}}}\n"), returns))
    }
    /// Select a known compile-time branch or emit a runtime conditional.
    /// A runtime branch cannot commit writes to compiler storage. An if/else
    /// terminates unconditionally only when both alternatives terminate.
    fn conditional(&mut self, s: &mut Scope, id: NodeId) -> Res<(String, bool)> {
        let n = self.node(id);
        let cond = n.as_conditional().unwrap();
        let looping = matches!(n.kind, AstKind::While | AstKind::Forever);
        let test = if let Some(v) = cond.condition {
            let x = self.expr(s, v, None)?;
            if !looping && self.node(v).flags & FLAG_COMPTIME != 0 {
                if let Some(Constant::Bool(condition)) = x.constant {
                    if condition {
                        return self.selected_block(s, &cond.children);
                    }
                    if let Some(other) = cond.branch {
                        if self.node(other).kind == AstKind::Else {
                            return self.selected_block(
                                s,
                                &self.node(other).as_conditional().unwrap().children,
                            );
                        }
                        return self.conditional(s, other);
                    }
                    return Ok((String::new(), false));
                }
            }
            if !x.ty.is("boolean") {
                return Err(error(n, "Condition must be boolean"));
            }
            x.code
        } else {
            "true".into()
        };
        let mut child = s.clone();
        child.runtime_branch = true;
        if looping {
            child.loops += 1;
        }
        let (mut body, ret) = self.block(&mut child, &cond.children)?;
        if looping && !self.freestanding {
            // Budget every iteration, including paths ending in continue.
            // Exported leaf functions have no trace frame. The runtime
            // falls back to the current scheduler or worker in that case.
            let task = if s.trace { "frame.task" } else { "NULL" };
            body.insert_str(
                0,
                &format!("if (lm_task_poll({task})) {{ {} }}\n", s.checkpoint()),
            );
        }
        if n.kind == AstKind::Else {
            return Ok((format!("{{\n{body}}}\n"), ret));
        }
        // Validate both runtime paths before eliding one. A constant runtime
        // condition must never change definite-return or mutation checks.
        let known = !s.allow_unsafe && self.level >= 2 && matches!(test.as_str(), "true" | "false");
        let mut code = format!(
            "{} ({test}) {{\n{body}}}\n",
            if looping { "while" } else { "if" }
        );
        if let Some(other) = cond.branch {
            let mut alternative = s.clone();
            alternative.runtime_branch = true;
            let (other, returns) = self.conditional(&mut alternative, other)?;
            if known && !looping {
                code = if test == "true" {
                    format!("{{{body}}}")
                } else {
                    format!("{{{other}}}")
                };
            } else {
                code += &format!("else {{ {other} }}");
            }
            return Ok((code, ret && returns));
        }
        if known && test == "false" {
            code.clear();
        } else if known && !looping {
            code = format!("{{{body}}}");
        }
        Ok((code, false))
    }
}

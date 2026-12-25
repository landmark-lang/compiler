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
        if self.in_cleanup {
            return "if (lm_task_unwinding()) goto cleanup_done; ".into();
        }
        let mut code = String::from("if (lm_task_unwinding()) { ");
        for (_, cleanup) in self.deferred.iter().rev() {
            code += cleanup;
        }
        if self.result.0.is_empty() || self.result.c() == "void" {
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
        let f = n.as_function().unwrap();
        let mut params = vec![];
        let mut receiver = false;
        let mut mutable = false;
        for &pid in &f.params {
            let p = self.node(pid);
            if p.id == "this" {
                if !params.is_empty() || receiver || !sub.contains_key("Self") {
                    return Err(error(p, "Invalid receiver"));
                }
                receiver = true;
                mutable = p.flags & FLAG_MUTABLE != 0;
            } else {
                let d = p
                    .as_variable()
                    .unwrap()
                    .data_type
                    .as_ref()
                    .ok_or_else(|| error(p, "Missing parameter type"))?;
                let t = self.ty(d, sub)?;
                params.push(if p.flags & FLAG_REFERENCE != 0 {
                    Ty::of("Ref", t)
                } else {
                    t
                });
            }
        }
        let result = self.ty(f.return_type.as_ref().unwrap(), sub)?;
        let name = if let Some(native) = attr(n, "native") {
            native.to_string()
        } else if n.flags & FLAG_EXTERNAL != 0 {
            n.id.clone()
        } else if n.flags & FLAG_EXPORTED != 0 {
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
        let n = self.node(id);
        let f = n.as_function().unwrap();
        let mut sig = self.signature(id, &sub).map_err(|e| error(n, e))?;
        if !known.is_empty() {
            let next = self.specializations.len();
            if next > 1000 {
                return Err(error(n, "Specialization quota exceeded"));
            }
            let key = self
                .specializations
                .entry((id, format!("{known:?}")))
                .or_insert(next);
            sig.name += &format!("_ct_{key}");
        }
        let name = &sig.name;
        if name.len() > 4096 {
            return Err(error(n, "Unbounded generic function expansion"));
        }
        if !self.seen.insert(name.clone())
            || attr(n, "native").is_some()
            || attr(n, "intrinsic").is_some()
        {
            return Ok(sig);
        }
        if n.flags & FLAG_NATIVE != 0 && n.flags & FLAG_EXTERNAL == 0 {
            return Err(error(n, "Function has no implementation"));
        }
        let mut scope = Scope {
            vars: self.module_vars(n.context.unwrap()),
            ns: n.context.unwrap(),
            result: sig.result.clone(),
            sub,
            ..Scope::default()
        };
        let mut args = vec![];
        let mut setup = String::new();
        if let Some(outer) = capture {
            args.push("void *capture".into());
            setup += "(void)capture;\n";
            let mut layout = String::from("unsigned char marker; ");
            for (key, val) in &outer.vars {
                layout += &format!("{} f_{key}; ", val.ty.c());
                let mut v = val.clone();
                v.code = format!("((struct cap_{name}*)capture)->f_{key}");
                scope.vars.insert(key.clone(), v);
            }
            self.definitions += &format!("struct cap_{name} {{ {layout} }};\n");
        }
        if sig.receiver {
            let t = scope.sub["Self"].clone();
            self.register(&t)?;
            args.push(format!("{} *self", t.c()));
            setup += "(void)self;\n";
            scope
                .vars
                .insert("this".into(), Value::new(t, "(*self)").place(sig.mutable));
        }
        for (&pid, t) in f.params.iter().skip(sig.receiver as usize).zip(&sig.params) {
            let p = self.node(pid);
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
            let code = if self.symbols.addressed.contains(&p.id) {
                let tag = self.register(t)?;
                let writable = p.flags & FLAG_MUTABLE != 0;
                setup += &format!(
                    "{c} *cell_{pid} = lm_cell(sizeof({c}),{tag},{writable}); *cell_{pid}=a_{pid};\n"
                );
                format!("(*cell_{pid})")
            } else {
                format!("a_{pid}")
            };
            scope.vars.insert(
                p.id.clone(),
                Value::new(t.clone(), code).place(p.flags & FLAG_MUTABLE != 0),
            );
        }
        self.register(&sig.result)?;
        if args.is_empty() {
            args.push("void".into());
        }
        let storage = if self.level >= 3 && n.flags & (FLAG_EXTERNAL | FLAG_EXPORTED) == 0 {
            "static inline "
        } else {
            ""
        };
        let decl = format!("{storage}{} {name}({})", sig.result.c(), args.join(", "));
        self.prototypes += &format!("{decl};\n");
        if n.flags & FLAG_EXTERNAL == 0 {
            let (body, returns) = self.block(&mut scope, &f.children)?;
            if !sig.result.is("void") && !returns {
                return Err(error(n, "Missing return on a reachable path"));
            }
            self.body += &format!("{decl} {{\n{setup}{body}}}\n");
        }
        Ok(sig)
    }

    /// Adapt a named function to the callback ABI. The adapter accepts the
    /// environment slot even when there are no captured values.
    pub(super) fn function_value(&mut self, name: &str, expected: Option<&Ty>) -> Res<Value> {
        let mut options = vec![];
        for id in self.symbols.candidates("", name) {
            let n = self.node(id);
            if n.flags & FLAG_COMPTIME != 0 || n.as_function().unwrap().generic_template.is_some() {
                continue;
            }
            let sig = self.signature(id, &Sub::new())?;
            let mut params = sig.params;
            params.push(sig.result);
            let ty = Ty("fn".into(), params);
            if expected.is_none_or(|e| *e == ty) {
                options.push((id, ty));
            }
        }
        let [(id, ty)] = options.as_slice() else {
            return Err(format!("Unknown identifier or ambiguous function {name}"));
        };
        let sig = self.specialize(*id, Sub::new(), None, &BTreeMap::new())?;
        self.register(ty)?;
        let wrapper = format!("lm_adapter_{id}");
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
            self.body += &format!(
                "{decl} {{(void)context; {ret}{}({});}}\n",
                sig.name,
                values.join(", ")
            );
        }
        Ok(Value::new(
            ty.clone(),
            format!("({}){{NULL,{wrapper}}}", ty.c()),
        ))
    }

    /// Allocate a capture record and snapshot visible bindings. The record
    /// must outlive the creating C stack frame because the callback can escape.
    pub(super) fn closure(&mut self, s: &Scope, id: NodeId) -> Res<Value> {
        let sig = self.specialize(id, s.sub.clone(), Some(s), &BTreeMap::new())?;
        let mut args = sig.params;
        args.push(sig.result);
        let ty = Ty("fn".into(), args);
        self.register(&ty)?;
        let name = sig.name;
        let mut fields = String::new();
        for (key, v) in &s.vars {
            fields += &format!("cap->f_{key}={}; ", v.code);
        }
        Ok(Value::new(
            ty.clone(),
            format!(
                "({{struct cap_{name} *cap=__lmk_chunk_alloc(sizeof(*cap)); {fields}({}){{cap,{name}}};}})",
                ty.c()
            ),
        ))
    }
    /// Resolve the initializer in the old scope, then install the new binding.
    ///
    /// Compiler storage has no C declaration. Bindings used by `ref` need
    /// address-stable cells. Global declarations and their initialization
    /// statements are emitted separately to preserve dependency order.
    pub(super) fn local(&mut self, s: &mut Scope, id: NodeId, out: &mut String) -> Res<()> {
        let n = self.node(id);
        let v = n.as_variable().unwrap();
        let expected = v
            .data_type
            .as_ref()
            .map(|t| self.ty(t, &s.sub))
            .transpose()?;
        let init = if let Some(expr) = v.initial_value {
            let value = if n.flags & FLAG_COMPTIME != 0 {
                self.evaluate(s, expr)?
            } else {
                self.expr(s, expr, expected.as_ref())?
            };
            if let Some(t) = &expected {
                self.convert(value, t, false)?
            } else {
                value
            }
        } else {
            let t = expected.ok_or("Missing variable type")?;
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
        let addressed = self.symbols.addressed.contains(&n.id);
        if global {
            let (name, star) = if addressed {
                (format!("cell_{id}"), "*")
            } else {
                (format!("v_{id}"), "")
            };
            self.body += &format!("static {c} {star}{name};\n");
        }
        let decl = if global {
            String::new()
        } else if addressed {
            format!("{c} *")
        } else {
            format!("{c} ")
        };
        let code = if addressed {
            *out += &format!(
                "{decl}cell_{id} = lm_cell(sizeof({c}),{tag},{mutable});\n*cell_{id} = {};\n",
                init.code
            );
            format!("(*cell_{id})")
        } else {
            *out += &format!("{decl}v_{id} = {};\n", init.code);
            format!("v_{id}")
        };
        let mut v = Value::new(init.ty, code).place(mutable);
        if !mutable {
            v.constant = init.constant;
            if v.constant.is_none()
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
                    v.constant = optimizer::evaluate(self.a, &self.symbols, vars, expr).ok();
                }
            }
        }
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
        for &id in &block.children {
            let n = self.node(id);
            if returns {
                break;
            }
            if n.kind == AstKind::CompileTime {
                self.compile_block(s, id)?;
                continue;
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
                    continue;
                }
            }
            match &n.value {
                AstValue::Variable(_) => self.local(s, id, &mut out).map_err(|e| error(n, e))?,
                AstValue::Directive(d) => match d.kind {
                    DirectiveKind::Return => {
                        if let Some(v) = d.arg1 {
                            if s.result.is("void") {
                                return Err(error(n, "Void function cannot return a value"));
                            }
                            let x = self.expr(s, v, Some(&s.result))?;
                            let x = self.convert(x, &s.result, false).map_err(|e| error(n, e))?;
                            if x.ty.is("Never") {
                                out += &format!("(void)({});\n", x.code);
                                returns = true;
                                continue;
                            } else {
                                out += &format!("{} result_{id} = {};\n", s.result.c(), x.code);
                            }
                        } else if !s.result.is("void") {
                            return Err(error(n, "Missing return value"));
                        }
                        for (_, code) in s.deferred.iter().rev() {
                            out += code;
                        }
                        out += &if s.result.is("void") {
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
                        // Never recursively expand the already registered defers
                        // into a cleanup expression. The runtime masks cancellation
                        // across suspensions until this expression finishes.
                        let mut cleanup = s.clone();
                        cleanup.deferred.clear();
                        cleanup.in_cleanup = true;
                        let x = self.expr(&cleanup, d.arg1.unwrap(), None)?;
                        s.deferred.push((s.loops, format!("{{ __label__ cleanup_done; bool previous=lm_cleanup_begin(); (void)({}); cleanup_done: lm_cleanup_end(previous); }}\n", x.code)));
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
                    out += &format!("(void)({});\n", x.code);
                    returns |= x.ty.is("Never");
                }
            }
        }
        if !returns {
            out += &s.finish_scope(start);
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
        if looping {
            // Budget every iteration, including paths ending in continue.
            body.insert_str(
                0,
                &format!(
                    "lmk_task_yield();\nif (lm_task_should_cancel()) {{ {} }}\n",
                    s.checkpoint()
                ),
            );
        }
        if n.kind == AstKind::Else {
            return Ok((format!("{{\n{body}}}\n"), ret));
        }
        // Validate both runtime paths before eliding one. A constant runtime
        // condition must never change definite-return or mutation checks.
        let known = self.level >= 2 && matches!(test.as_str(), "true" | "false");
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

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
        let call = member.as_function_call();
        if let Some(module) = ns.filter(|_| call.is_none()) {
            return self
                .globals
                .get(&(module, name.clone()))
                .cloned()
                .ok_or_else(|| format!("Unknown module value {name}"));
        }
        let mut args = vec![];
        if let Some(c) = call {
            for id in self.args(c) {
                args.push(self.expr(s, id, None)?);
            }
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
            return self.construct(ty, name, args);
        }
        if let Some(recv) = &receiver {
            if let Some((_, t)) = self
                .fields(&ty)?
                .into_iter()
                .find(|(field, _)| field == name)
            {
                let mut field = Value::new(t, format!("({}).f_{name}", recv.code));
                field.place = recv.place;
                field.writable = recv.writable;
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
            } else if let Some(val) = args.first() {
                owner = Ty::of("Ref", val.ty.clone());
            }
        }
        let explicit = call
            .and_then(|c| c.generic_template.as_ref())
            .into_iter()
            .flat_map(|g| &g.list)
            .map(|d| self.ty(d, &s.sub))
            .collect::<Res<_>>()?;
        self.invoke(s, owner, receiver, name, args, explicit, ns)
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
        let mut types = vec![];
        if let Some(g) = &c.generic_template {
            for d in &g.list {
                types.push(self.ty(d, &s.sub)?);
            }
        }
        let mut args = vec![];
        for (i, v) in self.args(c).into_iter().enumerate() {
            let candidates = self.symbols.candidates("", name);
            if candidates.len() == 1
                && self
                    .node(candidates[0])
                    .as_function()
                    .unwrap()
                    .params
                    .get(i)
                    .is_some_and(|&p| self.node(p).flags & FLAG_COMPTIME != 0)
            {
                args.push(self.evaluate(s, v)?);
            } else {
                args.push(self.expr(s, v, None)?);
            }
        }
        if name.is_empty() {
            let callee = self.expr(s, c.tagged.ok_or("Missing callee")?, None)?;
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
            return self.construct(t, name, args);
        }
        if let Some(t) = expected.filter(|t| self.is_enum(t)) {
            if self.variants(t)?.iter().any(|v| v.0 == *name) {
                return self.construct(t.clone(), name, args);
            }
        }
        let candidates = self.symbols.candidates("", name);
        if candidates
            .iter()
            .any(|&i| self.node(i).flags & FLAG_COMPTIME != 0)
        {
            return self.evaluate(s, id);
        }
        self.invoke(s, Ty::default(), None, name, args, types, None)
    }
    /// Evaluate the callback once, check that it has an entry point, then
    /// pass its environment and arguments using the exact function signature.
    fn call_value(&mut self, s: &Scope, callee: Value, args: Vec<Value>) -> Res<Value> {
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
            code += &format!("{} arg{i}={}; ", t.c(), self.convert(v, t, false)?.code);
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
        name: &str,
        args: Vec<Value>,
        explicit: Vec<Ty>,
        ns: Option<NodeId>,
    ) -> Res<Value> {
        let mut options = vec![];
        let mut mismatch = None;
        'candidate: for id in self.symbols.candidates(&owner.0, name) {
            let n = self.node(id);
            if ns.is_some() && n.context != ns {
                continue;
            }
            if n.scope & SCOPE_INTERNAL != 0 && n.context != Some(s.ns) && owner.0.is_empty() {
                continue;
            }
            let f = n.as_function().unwrap();
            if f.params.len() != args.len() + receiver.is_some() as usize {
                continue;
            }
            let mut sub = if owner.0.is_empty() {
                Sub::new()
            } else {
                self.sub(&owner)?
            };
            if let Some(g) = &f.generic_template {
                if !explicit.is_empty() && g.list.len() != explicit.len() {
                    continue;
                }
                let mut inferred = Sub::new();
                if explicit.is_empty() {
                    let names = g
                        .list
                        .iter()
                        .filter_map(|p| p.type_data)
                        .map(|id| self.node(id).id.clone())
                        .collect::<HashSet<_>>();
                    for (&p, v) in f.params.iter().skip(receiver.is_some() as usize).zip(&args) {
                        let param = self.node(p);
                        if let Some(d) = &param.as_variable().unwrap().data_type {
                            let ty = if param.flags & FLAG_REFERENCE != 0 && v.ty.is("Ref") {
                                &v.ty.1[0]
                            } else {
                                &v.ty
                            };
                            if let Err(reason) = infer(self.a, d, ty, &names, &mut inferred) {
                                mismatch = Some(reason);
                                continue 'candidate;
                            }
                        }
                    }
                }
                for (i, p) in g.list.iter().enumerate() {
                    let key = &self.node(p.type_data.ok_or("Missing type parameter")?).id;
                    let Some(t) = explicit.get(i).or_else(|| inferred.get(key)) else {
                        mismatch = Some(format!("Cannot infer {key} for {name}"));
                        continue 'candidate;
                    };
                    if t.is("void") {
                        continue 'candidate;
                    }
                    if let Err(reason) = self.bind(&mut sub, p, t) {
                        mismatch = Some(reason);
                        continue 'candidate;
                    }
                }
            } else if !explicit.is_empty() {
                continue;
            }
            let sig = self.signature(id, &sub)?;
            if sig.receiver != receiver.is_some() {
                continue;
            }
            if args
                .iter()
                .zip(&sig.params)
                .all(|(a, t)| self.convert(a.clone(), t, false).is_ok())
            {
                let score = args
                    .iter()
                    .zip(&sig.params)
                    .filter(|(a, t)| a.ty != **t)
                    .count();
                // Prefer a concrete declaration when it ties an inferred overload.
                options.push((
                    (score, f.generic_template.is_some()),
                    n.context != Some(s.ns),
                    id,
                    sub,
                    sig,
                ));
            }
        }
        options.sort_by_key(|v| (v.0, v.1));
        let Some((score, other, id, sub, sig)) = options.first() else {
            if let Some(reason) = mismatch {
                return Err(reason);
            }
            return Err(format!(
                "No compatible function {}::{name}({})",
                owner.label(),
                args.iter()
                    .map(|a| a.ty.label())
                    .collect::<Vec<_>>()
                    .join(", ")
            ));
        };
        if options
            .get(1)
            .is_some_and(|v| v.0 == *score && v.1 == *other)
        {
            return Err(format!("Ambiguous function {name}"));
        }
        let n = self.node(*id);
        if sig.mutable && !receiver.as_ref().is_some_and(|r| r.writable) {
            return Err(format!("{name} needs a mutable receiver"));
        }
        let args = args
            .into_iter()
            .zip(&sig.params)
            .map(|(v, t)| self.convert(v, t, false))
            .collect::<Res<Vec<_>>>()?;
        let mut known = BTreeMap::new();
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
            return self.intrinsic(op, receiver, args, sig.result.clone());
        }
        let sig = self.specialize(*id, sub.clone(), None, &known)?;
        let mut pre = String::new();
        let mut values = vec![];
        if let Some(x) = receiver {
            if x.place {
                pre += &format!("{} *recv=&({}); ", owner.c(), x.code);
            } else {
                pre += &format!("{} temp={}; {} *recv=&temp; ", owner.c(), x.code, owner.c());
            }
            values.push("recv".into());
        }
        for (i, v) in runtime_args.iter().enumerate() {
            pre += &format!("{} arg_{id}_{i}={}; ", v.ty.c(), v.code);
            values.push(format!("arg_{id}_{i}"));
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
    fn spawn_adapter(&mut self, work: &Value, result: &Ty) -> Res<String> {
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
        Ok(format!(
            r#"({{ {callback} *job=__lmk_chunk_alloc(sizeof(*job)); *job={}; if(!job->call) lm_fail("Unassigned task callback"); lm_spawn({adapter},job,sizeof({output})); }})"#,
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
        let r = receiver.as_ref().map(|v| v.code.as_str()).unwrap_or("");
        let (instance, arity) = match op {
            "spawn" | "array" | "box" | "recover" | "delete" | "move" => (false, 1),
            "new" => (false, 0),
            "address" | "empty" | "valid" | "read" | "lock" | "unlock" | "bytes" => (true, 0),
            "task_outcome" => (true, 0),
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
            "spawn" => self.spawn_adapter(&args[0], elem()?)?,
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
                format!("({{ {callback_type} *job=__lmk_chunk_alloc(sizeof(*job)); *job={}; if(!job->call) lm_fail(\"Unassigned task callback\"); lm_task_then({r},{adapter},job,sizeof({output_c})); }})", callback.code)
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
                format!("({{ {callback_type} *job=__lmk_chunk_alloc(sizeof(*job)); *job={}; if(!job->call) lm_fail(\"Unassigned task callback\"); lm_task_catch({r},{adapter},job,sizeof({output_c})); }})", callback.code)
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
                format!("({{ {c} initial={v}; ({c} *)lm_box(&initial,sizeof({c}),{tag}); }})")
            }
            "recover" => format!("lm_recover({},{})", args[0].code, self.register(elem()?)?),
            "delete" => format!("lm_delete({})", args[0].code),
            "move" => format!("lm_move({},__static)", args[0].code),
            "address" => format!("((void*)({r}))"),
            "empty" => format!("(({r})==NULL)"),
            "valid" => format!("lm_valid({r},sizeof(*({r})))"),
            "read" => {
                let c = result.c();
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
                format!(
                    r#"({{ {c} *ptr={r}; {c} replacement={value}; if(!lm_writable(ptr,sizeof(*ptr))) lm_fail("Invalid reference write"); (void)(*ptr=replacement); }})"#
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
                    format!("{elem} item={}; (void)({access}=item)", args[1].code)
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
        Ok(Value::new(result, code))
    }
}
/// Infer a consistent substitution from parameters, including nested tuples,
/// callbacks and parameterized types. An incompatible candidate cannot veto
/// a different overload with a matching signature.
fn infer(
    arena: &AstArena,
    d: &DataType,
    actual: &Ty,
    names: &HashSet<String>,
    out: &mut Sub,
) -> Res<()> {
    let name = d.typename.split('[').next().unwrap();
    if names.contains(name) {
        if let Some(old) = out.get(name) {
            if old != actual {
                return Err(format!(
                    "Conflicting types for {name}: {} and {}",
                    old.label(),
                    actual.label()
                ));
            }
        }
        out.insert(name.to_owned(), actual.clone());
    } else if matches!(name, "fn" | "tuple") && actual.is(name) {
        let Some(node) = d.type_data.and_then(|i| arena.get(i)) else {
            return Ok(());
        };
        let params = if let Some(f) = node.as_functional_type() {
            if let (Some(ret), Some(ty)) = (&f.return_type, actual.1.last()) {
                infer(arena, ret, ty, names, out)?;
            }
            &f.params
        } else {
            &node.as_block().ok_or("Malformed tuple type")?.children
        };
        for (&id, ty) in params.iter().zip(&actual.1) {
            if let Some(param) = arena.get(id).and_then(|n| n.type_operand.as_ref()) {
                infer(arena, param, ty, names, out)?;
            }
        }
    } else if let Some(g) = &d.template {
        for (p, t) in g.list.iter().zip(&actual.1) {
            infer(arena, p, t, names, out)?;
        }
    }
    Ok(())
}

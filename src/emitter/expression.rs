//! Typed expression lowering. Each result carries its C expression, concrete
//! type, addressability and any value known during compilation.

use super::*;
use AstOp::*;
impl Generator<'_> {
    /// Evaluate a required constant using only known bindings. Restore the
    /// declared result type after interpretation, including narrow integer types.
    pub(super) fn evaluate(&mut self, s: &Scope, id: NodeId) -> Res<Value> {
        if self
            .node(id)
            .as_expression()
            .is_some_and(|e| matches!(e.operator, Some(TypeOf | Typename | SizeOf)))
        {
            let out = self.lower(s, id, None)?;
            if out.constant.is_none() {
                return Err("Layout is unknown at compile time".into());
            }
            return Ok(out);
        }
        let vars = s
            .vars
            .iter()
            .filter_map(|(name, v)| v.constant.clone().map(|c| (name.clone(), c)))
            .collect();
        let c = optimizer::evaluate(self.a, &self.symbols, s.access(), s.sub.clone(), vars, id)?;
        // Staged aggregates normally thaw into a fresh arena. A static
        // image has no allocator and must not accidentally share mutable
        // storage between two evaluations of a compiler-known array.
        if self.freestanding && requires_array_storage(&c) {
            return Err(
                "Freestanding cannot materialize staged array storage. Use a literal in main"
                    .into(),
            );
        }
        let mut out = self.constant(c);
        if let Some(call) = self.node(id).as_function_call() {
            let candidates = self.symbols.free_functions(self.a, s.ns, &self.node(id).id);
            if let [func] = candidates.as_slice() {
                let f = self.node(*func).as_function().unwrap();
                if f.generic_template.is_none() {
                    let t = self.ty(f.return_type.as_ref().unwrap(), &s.sub)?;
                    out = self.convert(out, &t, false)?;
                } else if let (Some(g), Some(generics)) =
                    (&call.generic_template, &f.generic_template)
                {
                    let mut sub = s.sub.clone();
                    let args = g
                        .list
                        .iter()
                        .map(|v| self.ty(v, &s.sub))
                        .collect::<Res<Vec<_>>>()?;
                    self.semantics().bind_all(
                        &mut sub,
                        &generics.list,
                        &args,
                        &self.node(*func).id,
                        true,
                    )?;
                    out =
                        self.convert(out, &self.ty(f.return_type.as_ref().unwrap(), &sub)?, false)?;
                }
            }
        }
        self.register(&out.ty)?;
        Ok(out)
    }
    /// Run a statement or block at compile time. Restrict write access to
    /// mutable compiler bindings on a known path and commit the resulting values.
    pub(super) fn compile_block(&self, s: &mut Scope, id: NodeId) -> Res<()> {
        let bindings = s
            .vars
            .iter()
            .filter_map(|(key, v)| {
                v.constant.clone().map(|c| {
                    (
                        key.clone(),
                        (
                            c,
                            s.comptime.contains(key) && v.writable && !s.runtime_branch,
                            v.ty.label(),
                        ),
                    )
                })
            })
            .collect();
        let changes = optimizer::execute(
            self.a,
            &self.symbols,
            s.access(),
            s.sub.clone(),
            bindings,
            id,
        )
        .map_err(|e| error(self.node(id), e))?;
        for (key, (c, _, _)) in changes {
            if s.comptime.contains(&key) {
                let old = &s.vars[&key];
                let mut v = self.convert(self.constant(c), &old.ty, false)?;
                v.writable = old.writable;
                s.vars.insert(key, v);
            }
        }
        Ok(())
    }
    /// Materialize a known value while retaining its compile-time representation
    /// for later specialization. Strings and arrays still need runtime storage.
    pub(super) fn constant(&self, c: Constant) -> Value {
        let (ty, code) = match &c {
            Constant::Zero(_) | Constant::Pointer(None, _) => {
                let t = c.ty();
                let mut v = Value::new(t.clone(), format!("({}){{0}}", t.c()));
                v.constant = Some(c);
                return v;
            }
            Constant::Float32(f) => ("float32", format!("{f:?}f")),
            Constant::ArrayView(..)
            | Constant::Callable(..)
            | Constant::Address(_)
            | Constant::Context(_)
            | Constant::Pointer(Some(_), _)
            | Constant::Location(_) => {
                unreachable!("checked by the evaluator before materialization")
            }
            Constant::Integer(bits, name) => {
                // C has no portable 128-bit literal suffix. Assemble the
                // magnitude from two uint64_t limbs before the signed cast.
                let t = Ty::simple(name);
                let high = bits >> 64;
                let low = *bits as u64;
                let code = format!(
                    "(({})(((unsigned __int128)UINT64_C({high})<<64)|UINT64_C({low})))",
                    t.c()
                );
                let mut out = Value::new(t, code);
                out.constant = Some(c);
                return out;
            }
            Constant::Int(i) => (
                "int",
                if *i == i64::MIN {
                    "INT64_MIN".into()
                } else {
                    format!("INT64_C({i})")
                },
            ),
            Constant::Float(x) => ("float64", format!("{x:?}")),
            Constant::Bool(b) => ("boolean", b.to_string()),
            Constant::Str(v) => ("string", text(v)),
            Constant::Unit => ("void", "((void)0)".into()),
            Constant::Record {
                owner,
                types,
                fields,
            } => {
                let ty = Ty(
                    owner.clone(),
                    types.iter().map(|t| Ty::from_label(t)).collect(),
                );
                let mut init = fields
                    .iter()
                    .map(|(name, v)| format!(".f_{name}={}", self.constant(v.clone()).code))
                    .collect::<Vec<_>>();
                if init.is_empty() {
                    init.push("0".into());
                }
                let mut out = Value::new(ty.clone(), format!("({}){{{}}}", ty.c(), init.join(",")));
                out.constant = Some(c);
                return out;
            }
            Constant::Variant {
                owner,
                types,
                name,
                tag,
                fields,
            } => {
                let ty = Ty(
                    owner.clone(),
                    types.iter().map(|t| Ty::from_label(t)).collect(),
                );
                let mut code = format!("({}){{.tag={tag}", ty.c());
                for (i, v) in fields.iter().enumerate() {
                    code += &format!(",.data.v_{name}.p{i}={}", self.constant(v.clone()).code);
                }
                let mut value = Value::new(ty, code + "}");
                value.constant = Some(c);
                return value;
            }
            Constant::Array(items, elem) if items.is_empty() => {
                let mut v = Value::new(
                    Ty::of("Array", elem.clone()),
                    format!("lm_array(NULL,0,sizeof({}))", elem.c()),
                );
                v.constant = Some(c);
                return v;
            }
            Constant::Tuple(items) | Constant::Array(items, _) => {
                let values = items
                    .iter()
                    .map(|v| self.constant(v.clone()))
                    .collect::<Vec<_>>();
                let data = values
                    .iter()
                    .map(|v| v.code.as_str())
                    .collect::<Vec<_>>()
                    .join(", ");
                let mut value = if matches!(c, Constant::Tuple(_)) {
                    let ty = Ty(
                        "tuple".into(),
                        values.iter().map(|v| v.ty.clone()).collect(),
                    );
                    Value::new(ty.clone(), format!("({}){{{data}}}", ty.c()))
                } else {
                    let elem = values[0].ty.clone();
                    Value::new(
                        Ty::of("Array", elem.clone()),
                        format!(
                            "lm_array(({}[]){{{data}}},{},sizeof({}))",
                            elem.c(),
                            items.len(),
                            elem.c()
                        ),
                    )
                };
                value.constant = Some(c);
                return value;
            }
        };
        let mut value = Value::new(Ty::simple(ty), code);
        value.constant = Some(c);
        value
    }
    /// Check a conversion and produce its C expression. Check constant ranges
    /// immediately and emit an overflow check for runtime integer conversions.
    pub(super) fn convert(&self, v: Value, t: &Ty, explicit: bool) -> Res<Value> {
        if v.ty == *t || v.ty.is("Never") {
            return Ok(v);
        }
        if !v.ty.converts_to(t, explicit) {
            return Err(format!("Expected {}, got {}", t.label(), v.ty.label()));
        }
        let code = if (v.ty.integer() && t.integer())
            || ((v.ty.float() || v.ty.integer()) && t.float())
        {
            if let Some(value @ Constant::Integer(..)) = &v.constant {
                value.at_width(&t.0)?;
            }
            if let Some(Constant::Int(i)) = &v.constant {
                optimizer::check_range(*i, &t.0)?;
            }
            if t.integer() && v.ty.integer() && v.constant.is_none() {
                format!(
                    "({{ {} converted; if(__builtin_add_overflow({},0,&converted))lm_fail(\"Integer conversion overflow\"); converted; }})",
                    t.c(),
                    v.code
                )
            } else {
                format!("(({})({}))", t.c(), v.code)
            }
        } else if explicit && t.is("string") {
            if self.freestanding {
                return Err("Freestanding cannot allocate formatted strings".into());
            }
            let func = if v.ty.float() {
                "lm_float"
            } else if v.ty.integer() {
                if v.ty.0.starts_with('u') {
                    "lm_unsigned"
                } else {
                    "lm_decimal"
                }
            } else if v.ty.is("boolean") {
                return Ok(Value::new(
                    t.clone(),
                    format!("({} ? {} : {})", v.code, text("true"), text("false")),
                ));
            } else {
                return Err(format!("Cannot convert {} to string", v.ty.label()));
            };
            format!("{func}({})", v.code)
        } else if t.is("any") && v.ty.is("Ref") {
            format!("((void*)({}))", v.code)
        } else {
            return Err(format!("Expected {}, got {}", t.label(), v.ty.label()));
        };
        let mut out = Value::new(t.clone(), code);
        if (t.integer() || t.float()) && (v.ty.integer() || v.ty.float()) {
            out.constant = v.constant.map(|value| value.convert_to(&t.0)).transpose()?;
        }
        Ok(out)
    }
    /// Entry point for expression lowering. An expected type supplies context
    /// for literals and constructors. Callers enforce the final conversion.
    pub(super) fn expr(&mut self, s: &Scope, id: NodeId, expected: Option<&Ty>) -> Res<Value> {
        let n = self.node(id);
        if self.freestanding && matches!(&n.value, AstValue::Function(_)) {
            return Err(error(n, "Freestanding cannot allocate closures"));
        }
        if s.worker {
            let allowed = match &n.value {
                AstValue::Literal(_) | AstValue::Expression(_) => true,
                AstValue::Identifier(_) => s.vars.contains_key(&n.id),
                AstValue::PropertyReference(r) => !r.is_static,
                _ => false,
            };
            if !allowed {
                return Err(error(
                    n,
                    "Worker isolation forbids globals, captures and ordinary calls",
                ));
            }
        }
        // Nested calls temporarily replace the active expression. Restore
        // it on failure as well so later diagnostics keep their own sites.
        let prior = self.facts.as_mut().and_then(|facts| facts.site.replace(id));
        let v = if n.flags & FLAG_COMPTIME != 0 {
            self.evaluate(s, id)
        } else {
            self.lower(s, id, expected)
        };
        if let Some(facts) = self.facts.as_mut() {
            facts.site = prior;
            if let Ok(value) = &v {
                let site = n
                    .as_property_reference()
                    .and_then(|p| p.value)
                    .unwrap_or(id);
                facts
                    .types
                    .entry(site)
                    .or_default()
                    .insert(value.ty.clone());
            }
        }
        let v = v.map_err(|e| error(n, e))?;
        if self.freestanding {
            self.register(&v.ty).map_err(|e| error(n, e))?;
        }
        if s.worker && !v.ty.transferable() && !v.ty.is("void") {
            return Err(error(n, "Worker expression is not transferable"));
        }
        Ok(v)
    }
    /// Dispatch by AST shape after handling required compile-time evaluation.
    fn lower(&mut self, s: &Scope, id: NodeId, expected: Option<&Ty>) -> Res<Value> {
        let n = self.node(id);
        match &n.value {
            AstValue::Literal(text) if n.kind == AstKind::ContextLiteral => {
                self.context_literal(s, text)
            }
            AstValue::Literal(_) => Ok(self.constant(optimizer::literal(n)?)),
            AstValue::Identifier(_) => {
                if let Some(v) = s.vars.get(&n.id) {
                    return Ok(v.clone());
                }
                if let Some(t) = expected.filter(|t| self.is_enum(t)) {
                    return self.construct(s, t.clone(), &n.id, vec![]);
                }
                self.function_value(s, &n.id, expected)
            }
            AstValue::FunctionCall(c) => self.call(s, id, c, expected),
            AstValue::PropertyReference(r) => self.member(s, r, expected),
            AstValue::Function(_) => self.closure(s, id, expected),
            AstValue::Expression(e) => self.operator(s, e),
            AstValue::MatchBody(m) => self.match_expr(s, id, m, expected),
            AstValue::ObjectLiteral(obj) => {
                let t = self.ty(obj.data_type.as_ref().unwrap(), &s.sub)?;
                self.semantics().check_literal(&t)?;
                self.register(&t)?;
                let fields = self.fields(&t)?;
                // C does not order initializer expressions. Emit one full
                // statement per field so calls observe Landmark source order.
                let mut init = format!("({{ {} record_value={{0}}; ", t.c());
                let mut seen = HashSet::new();
                for p in &obj.properties {
                    if !seen.insert(&p.name) {
                        return Err(format!("Duplicate field {}", p.name));
                    }
                    let (_, field) = fields
                        .iter()
                        .find(|(name, _)| name == &p.name)
                        .ok_or_else(|| format!("Unknown field {}", p.name))?;
                    self.symbols
                        .field_access(self.a, &s.access(), &t.0, &p.name)?;
                    let value = self.expr(s, p.value.unwrap(), Some(field))?;
                    init += &format!(
                        "record_value.f_{}={}; ",
                        p.name,
                        self.convert(value, field, false)?.transfer()
                    );
                }
                Ok(Value::new(t, init + "record_value; })"))
            }
            AstValue::Block(b) => self.aggregate(s, id, b, expected, false),
            _ => Err(format!("Unsupported expression {:?}", n.kind)),
        }
    }
    /// Explicit casts and opt-in array argument conversions share overload
    /// selection, including a user-defined Into implementation.
    fn cast(&mut self, s: &Scope, a: Value, t: &Ty) -> Res<Value> {
        if a.ty != *t && self.symbols.has_operator(&a.ty, "as", 1) {
            return self.invoke(
                s,
                a.ty.clone(),
                Some(a),
                Lookup::Operator("as", Some(t)),
                vec![],
                vec![],
            );
        }
        self.convert(a, t, true)
    }

    /// Build literals in source order. Stringifying calls convert each element
    /// before choosing its storage, without boxing or relaxing array typing.
    pub(super) fn aggregate(
        &mut self,
        s: &Scope,
        id: NodeId,
        b: &LmkBlock,
        expected: Option<&Ty>,
        stringify: bool,
    ) -> Res<Value> {
        let list = self.node(id).kind == AstKind::ListLiteral;
        let mut types = vec![];
        let mut values = vec![];
        let mut init = String::new();
        let mut elem = expected.filter(|t| t.is("Array")).map(|t| t.1[0].clone());
        for (i, &child) in b.children.iter().enumerate() {
            let target = if list {
                elem.as_ref()
            } else {
                expected.and_then(|t| t.1.get(i))
            };
            let v = self.expr(s, child, if stringify { None } else { target })?;
            let v = if stringify {
                // An implicit conversion has no call token of its own. Do
                // not attach its definition to the enclosing method call.
                let site = self.facts.as_mut().and_then(|facts| facts.site.take());
                let converted = self.cast(s, v, &Ty::simple("string"));
                if let Some(facts) = self.facts.as_mut() {
                    facts.site = site;
                }
                converted.map_err(|msg| error(self.node(child), msg))?
            } else if let Some(t) = target {
                self.convert(v, t, false)?
            } else {
                v
            };
            if list {
                elem = Some(v.ty.clone());
            }
            init += &format!("{} element_{id}_{i}={}; ", v.ty.c(), v.transfer());
            if list {
                init += &self.hold(&v.ty, "lm_destination()", &format!("element_{id}_{i}"))?;
            }
            types.push(v.ty);
            values.push(format!("element_{id}_{i}"));
        }
        if list {
            let t = elem.ok_or("Empty list requires an array type")?;
            self.register(&t)?;
            if self.freestanding {
                // The entry runs once. Each literal outside loops can safely
                // own a distinct static array, even when its view escapes.
                if !s.entry || s.loops != 0 {
                    return Err("Freestanding array literals require main outside a loop".into());
                }
                let count = values.len();
                let c = t.c();
                let mut code = format!("({{ {init} static {c} backing_{id}[{}]; ", count.max(1));
                for (index, item) in values.iter().enumerate() {
                    code += &format!("backing_{id}[{index}]={item}; ");
                }
                code += &format!("(lmk_Array){{backing_{id},{count},sizeof({c})}}; }})");
                return Ok(Value::new(Ty::of("Array", t), code));
            }
            let data = if values.is_empty() {
                "NULL".into()
            } else {
                format!("({}[]){{{}}}", t.c(), values.join(", "))
            };
            Ok(Value::new(
                Ty::of("Array", t.clone()),
                format!(
                    "({{ {init} lm_array({data},{},sizeof({})); }})",
                    values.len(),
                    t.c()
                ),
            ))
        } else {
            let t = Ty("tuple".into(), types);
            self.register(&t)?;
            Ok(Value::new(
                t.clone(),
                format!("({{ {init} ({}){{{}}}; }})", t.c(), values.join(", ")),
            ))
        }
    }

    /// Resolve a type operand or inspect an expression without emitting its effects.
    fn operand_type(&mut self, s: &Scope, id: NodeId) -> Res<Ty> {
        let n = self.node(id);
        if let Some(t) = &n.type_operand {
            return self.ty(t, &s.sub);
        }
        if let Some(t) = s.sub.get(&n.id) {
            return Ok(t.clone());
        }
        if self
            .symbols
            .types
            .contains_key(&self.symbols.type_key(s.ns, &n.id)?)
        {
            return self.ty(
                &DataType {
                    typename: n.id.clone(),
                    type_data: Some(id),
                    ..Default::default()
                },
                &s.sub,
            );
        }
        Ok(self.expr(s, id, None)?.ty)
    }
    /// Distinguish borrow, reflection, mutation and overloaded operations.
    /// Handle indexed assignment before lowering the getter so the setter can
    /// receive the original receiver, index and replacement exactly once.
    fn operator(&mut self, s: &Scope, e: &LmkExpression) -> Res<Value> {
        let op = e.operator.ok_or("Missing operator")?;
        let right = e.right.ok_or("Missing operand")?;
        if matches!(op, TypeOf | SizeOf | Typename) {
            let t = self.operand_type(s, right)?;
            let code = self.register(&t)?;
            return Ok(match op {
                Typename => self.constant(Constant::Str(t.label())),
                TypeOf => self.constant(Constant::Int(code as i64)),
                _ => self.constant(Constant::Int(
                    self.semantics()
                        .layout(&t)?
                        .size
                        .try_into()
                        .map_err(|_| "Layout too large for int")?,
                )),
            });
        }
        let Some(left) = e.left else {
            let x = self.expr(s, right, None)?;
            if op == Await {
                // The runtime owns the result after the producer returns. Copy
                // it by value so an awaited Ref[T] keeps exactly one pointer.
                if !x.ty.is("Task") || x.ty.1.len() != 1 {
                    return Err(format!("await expects Task[T], got {}", x.ty.label()));
                }
                let result = x.ty.1[0].clone();
                let c = result.c();
                // Outcome views and producers returning TaskOutcome directly
                // use the same typed copy. Failed waits never expose a zero T.
                let check = s.checkpoint();
                return Ok(Value::new(
                    result,
                    format!(
                        "({{ lm_Task *await_target={}; {c} await_value={{0}}; lm_AwaitStatus await_status=lm_await_into(await_target,&await_value,sizeof(await_value)); if(await_status!=LM_AWAIT_READY) lm_propagate(await_target,await_status); {check} await_value; }})",
                        x.code
                    ),
                ));
            }
            if op == ObjectReference {
                if !x.place || x.ty.is("Ref") {
                    return Err("ref requires addressable non-reference storage".into());
                }
                let t = Ty::of("Ref", x.ty);
                self.sub(&t)?;
                return Ok(Value::new(t, format!("&({})", x.code)));
            }
            let token = if op == Not { "!" } else { "-" };
            if self.symbols.has_operator(&x.ty, token, 1) {
                return self.invoke(
                    s,
                    x.ty.clone(),
                    Some(x),
                    Lookup::Operator(token, None),
                    vec![],
                    vec![],
                );
            }
            return match op {
                Not if x.ty.is("boolean") => Ok(Value::new(x.ty, format!("(!({}))", x.code))),
                UnaryNegate if x.ty.integer() || x.ty.float() => {
                    self.math(Value::new(x.ty.clone(), "0"), x, "-")
                }
                _ => Err("Illegal unary operand".into()),
            };
        };
        if matches!(
            op,
            InlineAssign
                | AssignAdd
                | AssignSubtract
                | AssignMultiply
                | AssignDivide
                | AssignRemainder
        ) {
            if let Some(sub) = self
                .node(left)
                .as_expression()
                .filter(|e| e.operator == Some(SubscriptGet))
            {
                let a = self.expr(s, sub.left.unwrap(), None)?;
                let key = self.expr(s, sub.right.unwrap(), None)?;
                let rhs = self.expr(s, right, None)?;
                return self.index_assign(s, op, a, key, rhs);
            }
        }
        let a = self.expr(s, left, None)?;
        if matches!(op, InstanceOf | Typecast) {
            let t = if op == InstanceOf {
                let d = self
                    .node(right)
                    .type_operand
                    .as_ref()
                    .ok_or("Missing type after is")?;
                self.semantics().pattern(d, &s.sub)?
            } else {
                self.operand_type(s, right)?
            };
            if op == InstanceOf {
                let yes = self.semantics().satisfies(&a.ty, &t);
                return Ok(Value::new(
                    Ty::simple("boolean"),
                    format!("((void)({}), {yes})", a.code),
                ));
            }
            return self.cast(s, a, &t);
        }
        let token = op
            .spelling()
            .ok_or_else(|| format!("Unsupported operator {op:?}"))?;
        let assignment = matches!(
            op,
            InlineAssign
                | AssignConstruct
                | AssignAdd
                | AssignSubtract
                | AssignMultiply
                | AssignDivide
                | AssignRemainder
        );
        if assignment && (!a.place || !a.writable) {
            return Err("Assignment requires a mutable location".into());
        }
        let b = self.expr(s, right, if assignment { Some(&a.ty) } else { None })?;
        if self.symbols.has_operator(&a.ty, token, 2) {
            return self.invoke(
                s,
                a.ty.clone(),
                Some(a),
                Lookup::Operator(token, None),
                vec![b],
                vec![],
            );
        }
        if assignment {
            let b = self.convert(b, &a.ty, false)?;
            if matches!(op, InlineAssign | AssignConstruct) {
                let owner = a.storage.as_deref().unwrap_or("lm_region_of(previous)");
                let hold = if s.worker {
                    String::new()
                } else {
                    self.hold(&a.ty, owner, "replacement")?
                };
                if let Some(drop) = self.drop_helper(&a.ty)? {
                    let c = a.ty.c();
                    let flag = a
                        .owner_flag
                        .as_ref()
                        .map(|v| format!("{v}=true;"))
                        .unwrap_or_default();
                    if a.owner_flag.is_some() && a.owner_flag == b.owner_flag {
                        return Ok(a);
                    }
                    let code=format!("({{ {c} *previous=&({}); {c} replacement={}; {hold}{drop}(previous); *previous=replacement; {flag} {} (void)0; }})",
                        a.code,b.transfer(),s.checkpoint());
                    return Ok(Value::new(Ty::simple("void"), code));
                }
                if !hold.is_empty() {
                    let c = a.ty.c();
                    return Ok(Value::new(a.ty,format!("({{ {c} *previous=&({}); {c} replacement={}; {hold} *previous=replacement; }})",a.code,b.code)));
                }
                return Ok(Value::new(a.ty, format!("({} = {})", a.code, b.code)));
            }
            let v = self.math(Value::new(a.ty.clone(), "(*dest)"), b, &token[..1])?;
            return Ok(Value::new(
                a.ty.clone(),
                format!(
                    "({{ {} *dest=&({}); *dest={}; }})",
                    a.ty.c(),
                    a.code,
                    v.code
                ),
            ));
        }
        let boolean = Ty::simple("boolean");
        if matches!(op, ConditionalAnd | ConditionalOr) && a.ty == boolean && b.ty == boolean {
            return Ok(Value::new(
                boolean,
                format!("({} {token} {})", a.code, b.code),
            ));
        }
        if matches!(op, Equals | NotEquals) && a.ty == b.ty && a.ty.is("string") {
            return Ok(Value::new(
                boolean,
                format!(
                    "({{ lmk_String lstr={1}; lmk_String rstr={2}; {0}lm_equal(lstr,rstr); }})",
                    if op == NotEquals { "!" } else { "" },
                    a.code,
                    b.code
                ),
            ));
        }
        if matches!(
            op,
            Lesser | Greater | LesserOrEqual | GreaterOrEqual | Equals | NotEquals
        ) {
            if !(a.ty.integer()
                || a.ty.float()
                || matches!(op, Equals | NotEquals)
                    && (a.ty == boolean || a.ty.is("Ref") || a.ty.is("any")))
            {
                return Err("Invalid comparison".into());
            }
            let b = self.convert(b, &a.ty, false)?;
            return Ok(Value::new(
                boolean,
                format!(
                    "({{ {} lhs={}; {} rhs={}; lhs {token} rhs; }})",
                    a.ty.c(),
                    a.code,
                    b.ty.c(),
                    b.code
                ),
            ));
        }
        self.math(a, b, token)
    }
    /// Freeze the receiver address and key before the read. A compound
    /// operation reads exactly once, evaluates its right operand next, then
    /// passes the replacement to the same object's setter.
    fn index_assign(
        &mut self,
        s: &Scope,
        op: AstOp,
        a: Value,
        key: Value,
        rhs: Value,
    ) -> Res<Value> {
        if !a.place || !a.writable {
            return Err("Indexed assignment needs a mutable receiver".into());
        }
        let owner = a.ty.clone();
        let mut pre = format!(
            "{} *indexed_object=&({}); {} indexed_key={}; ",
            owner.c(),
            a.code,
            key.ty.c(),
            key.code
        );
        let recv = Value::new(owner.clone(), "(*indexed_object)").place(true);
        let key = Value::new(key.ty, "indexed_key");
        let value = if op == InlineAssign {
            rhs
        } else {
            let get = self.invoke(
                s,
                owner.clone(),
                Some(recv.clone()),
                Lookup::Operator("[]", None),
                vec![key.clone()],
                vec![],
            )?;
            pre += &format!("{} indexed_item={}; ", get.ty.c(), get.code);
            let item = Value::new(get.ty, "indexed_item").place(true);
            let token = op.spelling().unwrap();
            if self.symbols.has_operator(&item.ty, token, 2) {
                let assign = self.invoke(
                    s,
                    item.ty.clone(),
                    Some(item.clone()),
                    Lookup::Operator(token, None),
                    vec![rhs],
                    vec![],
                )?;
                pre += &format!("(void)({}); ", assign.code);
                item
            } else if self.symbols.has_operator(&item.ty, &token[..1], 2) {
                self.invoke(
                    s,
                    item.ty.clone(),
                    Some(item),
                    Lookup::Operator(&token[..1], None),
                    vec![rhs],
                    vec![],
                )?
            } else {
                let rhs = self.convert(rhs, &item.ty, false)?;
                self.math(item, rhs, &token[..1])?
            }
        };
        let set = self.invoke(
            s,
            owner,
            Some(recv),
            Lookup::Operator("[]=", None),
            vec![key, value],
            vec![],
        )?;
        Ok(Value::new(set.ty, format!("({{ {pre}{}; }})", set.code)))
    }
    /// Sequence operands and guard invalid integer operations before executing
    /// them in C. Floor division adjusts a truncated quotient when signs differ
    /// and a nonzero remainder exists.
    fn math(&self, a: Value, b: Value, op: &str) -> Res<Value> {
        if !a.ty.integer() && !a.ty.float() {
            return Err(format!("Invalid {op} on {}", a.ty.label()));
        }
        let t = if b.ty.float() {
            b.ty.clone()
        } else {
            a.ty.clone()
        };
        let b = self.convert(b, &t, false)?;
        let c = t.c();
        let expr = if t.float() && matches!(op, "+" | "-" | "*" | "/") {
            if op == "/" {
                r#"({ if (y == 0) lm_fail("Division by zero"); x / y; })"#.into()
            } else {
                format!("x {op} y")
            }
        } else if !t.integer() {
            return Err(format!("{op} requires integers"));
        } else {
            match op {
                "+" | "-" | "*" => {
                    let builtin = match op {
                        "+" => "add",
                        "-" => "sub",
                        _ => "mul",
                    };
                    format!(
                        r#"({{ {c} z; if(__builtin_{builtin}_overflow(x,y,&z)) lm_fail("Integer overflow"); z; }})"#
                    )
                }
                "/" | "/~" | "%" => {
                    let test = if t.0.starts_with("int") {
                        r#"if(y==-1 && x<0){ __typeof__(x) z; if(__builtin_sub_overflow(0,x,&z))lm_fail("Division overflow"); }"#
                    } else {
                        ""
                    };
                    let calc = match op {
                        "/~" if t.0.starts_with("int") => "x/y - ((x%y!=0)&&((x<0)!=(y<0)))",
                        "%" => "x%y",
                        _ => "x/y",
                    };
                    format!(r#"({{if(!y)lm_fail("Division by zero"); {test} {calc}; }})"#)
                }
                "&" | "|" | "^" => format!("x {op} y"),
                ">>" | "<<" => {
                    let left = if op == "<<" {
                        "(unsigned __int128)x"
                    } else {
                        "x"
                    };
                    format!(
                        r#"({{if((unsigned __int128)y>=sizeof(x)*8)lm_fail("Invalid shift"); ({c})({left} {op} y);}})"#
                    )
                }
                _ => return Err(format!("Unsupported arithmetic {op}")),
            }
        };
        Ok(Value::new(
            t,
            format!("({{ {c} x={}; {c} y={}; ({c})({expr}); }})", a.code, b.code),
        ))
    }
}

/// Detect array backing storage even inside a nested staged record or enum.
fn requires_array_storage(c: &Constant) -> bool {
    match c {
        Constant::Array(..) => true,
        Constant::Record { fields, .. } => fields.values().any(requires_array_storage),
        Constant::Tuple(items) | Constant::Variant { fields: items, .. } => {
            items.iter().any(requires_array_storage)
        }
        _ => false,
    }
}

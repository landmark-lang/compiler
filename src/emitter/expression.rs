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
        let c = optimizer::evaluate(self.a, &self.symbols, vars, id)?;
        let mut out = self.constant(c);
        if let Some(call) = self.node(id).as_function_call() {
            let candidates = self.symbols.candidates("", &self.node(id).id);
            if let [func] = candidates.as_slice() {
                let f = self.node(*func).as_function().unwrap();
                if f.generic_template.is_none() {
                    let t = self.ty(f.return_type.as_ref().unwrap(), &s.sub)?;
                    out = self.convert(out, &t, false)?;
                } else if let (Some(g), Some(generics)) =
                    (&call.generic_template, &f.generic_template)
                {
                    let mut sub = s.sub.clone();
                    for (p, v) in generics.list.iter().zip(&g.list) {
                        self.bind(&mut sub, p, &self.ty(v, &s.sub)?)?;
                    }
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
                            v.ty.0.clone(),
                        ),
                    )
                })
            })
            .collect();
        let changes = optimizer::execute(self.a, &self.symbols, bindings, id)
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
            Constant::Pointer(..) | Constant::Location(_) => {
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
            Constant::Tuple(items) | Constant::Array(items) => {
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
        if t.integer() && v.ty.integer() {
            out.constant = v.constant.map(|value| value.at_width(&t.0)).transpose()?;
        }
        Ok(out)
    }
    /// Entry point for expression lowering. An expected type supplies context
    /// for literals and constructors. Callers enforce the final conversion.
    pub(super) fn expr(&mut self, s: &Scope, id: NodeId, expected: Option<&Ty>) -> Res<Value> {
        let n = self.node(id);
        if n.flags & FLAG_COMPTIME != 0 {
            return self.evaluate(s, id).map_err(|e| error(n, e));
        }
        self.lower(s, id, expected).map_err(|e| error(n, e))
    }
    /// Dispatch by AST shape after handling required compile-time evaluation.
    fn lower(&mut self, s: &Scope, id: NodeId, expected: Option<&Ty>) -> Res<Value> {
        let n = self.node(id);
        match &n.value {
            AstValue::Literal(_) => Ok(self.constant(optimizer::literal(n)?)),
            AstValue::Identifier(_) => {
                if let Some(v) = s.vars.get(&n.id) {
                    return Ok(v.clone());
                }
                if let Some(t) = expected.filter(|t| self.is_enum(t)) {
                    return self.construct(t.clone(), &n.id, vec![]);
                }
                self.function_value(&n.id, expected)
            }
            AstValue::FunctionCall(c) => self.call(s, id, c, expected),
            AstValue::PropertyReference(r) => self.member(s, r, expected),
            AstValue::Function(_) => self.closure(s, id),
            AstValue::Expression(e) => self.operator(s, e),
            AstValue::MatchBody(m) => self.match_expr(s, id, m, expected),
            AstValue::ObjectLiteral(obj) => {
                let t = self.ty(obj.data_type.as_ref().unwrap(), &s.sub)?;
                if t.is("Ref") || t.is("Array") || t.is("Task") || optimizer::io_object(&t.0) {
                    return Err("Opaque type cannot be constructed by fields".into());
                }
                self.register(&t)?;
                let fields = self.fields(&t)?;
                let mut init = vec![];
                let mut seen = HashSet::new();
                for p in &obj.properties {
                    if !seen.insert(&p.name) {
                        return Err(format!("Duplicate field {}", p.name));
                    }
                    let (_, field) = fields
                        .iter()
                        .find(|(name, _)| name == &p.name)
                        .ok_or_else(|| format!("Unknown field {}", p.name))?;
                    let value = self.expr(s, p.value.unwrap(), Some(field))?;
                    init.push(format!(
                        ".f_{}={}",
                        p.name,
                        self.convert(value, field, false)?.code
                    ));
                }
                if init.is_empty() {
                    init.push("0".into());
                }
                Ok(Value::new(
                    t.clone(),
                    format!("({}){{{}}}", t.c(), init.join(", ")),
                ))
            }
            AstValue::Block(b) => {
                let list = n.kind == AstKind::ListLiteral;
                let mut types = vec![];
                let mut values = vec![];
                let mut elem = expected.filter(|t| t.is("Array")).map(|t| t.1[0].clone());
                for (i, &child) in b.children.iter().enumerate() {
                    let target = if list {
                        elem.as_ref()
                    } else {
                        expected.and_then(|t| t.1.get(i))
                    };
                    let v = self.expr(s, child, target)?;
                    let v = if let Some(t) = target {
                        self.convert(v, t, false)?
                    } else {
                        v
                    };
                    if list {
                        elem = Some(v.ty.clone());
                    }
                    types.push(v.ty);
                    values.push(v.code);
                }
                if list {
                    let t = elem.ok_or("Empty list requires an array type")?;
                    self.register(&t)?;
                    let data = if values.is_empty() {
                        "NULL".into()
                    } else {
                        format!("({}[]){{{}}}", t.c(), values.join(", "))
                    };
                    Ok(Value::new(
                        Ty::of("Array", t.clone()),
                        format!("lm_array({data},{},sizeof({}))", values.len(), t.c()),
                    ))
                } else {
                    let t = Ty("tuple".into(), types);
                    self.register(&t)?;
                    Ok(Value::new(
                        t.clone(),
                        format!("({}){{{}}}", t.c(), values.join(", ")),
                    ))
                }
            }
            _ => Err(format!("Unsupported expression {:?}", n.kind)),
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
                _ => {
                    if let Some(size) = optimizer::primitive_size(&t.0) {
                        self.constant(Constant::Int(size))
                    } else {
                        Value::new(Ty::simple("int"), format!("((int64_t)sizeof({}))", t.c()))
                    }
                }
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
            if let Some(method) = self.overload(&x.ty, token, 1) {
                return self.invoke(s, x.ty.clone(), Some(x), &method, vec![], vec![], None);
            }
            return match op {
                Not if x.ty.is("boolean") => Ok(Value::new(x.ty, format!("(!({}))", x.code))),
                UnaryNegate if x.ty.integer() || x.ty.float() => {
                    self.math(Value::new(x.ty.clone(), "0"), x, "-")
                }
                _ => Err("Illegal unary operand".into()),
            };
        };
        if op == InlineAssign {
            if let Some(sub) = self
                .node(left)
                .as_expression()
                .filter(|e| e.operator == Some(SubscriptGet))
            {
                let a = self.expr(s, sub.left.unwrap(), None)?;
                if let Some(method) = self.overload(&a.ty, "[]=", 3) {
                    let index = self.expr(s, sub.right.unwrap(), None)?;
                    let v = self.expr(s, right, None)?;
                    return self.invoke(
                        s,
                        a.ty.clone(),
                        Some(a),
                        &method,
                        vec![index, v],
                        vec![],
                        None,
                    );
                }
            }
        }
        let a = self.expr(s, left, None)?;
        if matches!(op, InstanceOf | Typecast) {
            let t = self.operand_type(s, right)?;
            if op == InstanceOf {
                let yes = t == a.ty;
                return Ok(Value::new(
                    Ty::simple("boolean"),
                    format!("((void)({}), {yes})", a.code),
                ));
            }
            if let Some(method) = self.overload(&a.ty, "as", 1) {
                let v = self.invoke(s, a.ty.clone(), Some(a), &method, vec![], vec![], None)?;
                return self.convert(v, &t, false);
            }
            return self.convert(a, &t, true);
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
        if let Some(method) = self.overload(&a.ty, token, 2) {
            return self.invoke(s, a.ty.clone(), Some(a), &method, vec![b], vec![], None);
        }
        if assignment {
            let b = self.convert(b, &a.ty, false)?;
            if matches!(op, InlineAssign | AssignConstruct) {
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
                    "{}lm_equal({},{})",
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
    /// Use total arity to distinguish unary and binary uses of the same token.
    fn overload(&self, t: &Ty, token: &str, arity: usize) -> Option<String> {
        self.symbols
            .operators
            .get(&(t.0.clone(), token.into(), arity))
            .cloned()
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

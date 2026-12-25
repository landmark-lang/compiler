//! Constant evaluation is mandatory for comptime and optional for optimization.
//! Never execute native functions or read mutable runtime storage here.
mod integer;
mod storage;
use crate::{
    ast::*,
    resolver::symbols::{attr, Symbols},
};
use std::collections::HashMap;
use AstOp::*;
type Res<T> = Result<T, String>;

/// Split a parser-normalized name only at the outer argument separators.
/// Names entering this helper have already passed bracket balancing.
pub(crate) fn type_parts(label: &str) -> (&str, Vec<String>) {
    let Some((name, tail)) = label.split_once('[') else {
        return (label, vec![]);
    };
    let args = tail.strip_suffix(']').unwrap_or(tail);
    let mut depth = 0;
    let mut start = 0;
    let mut fields = vec![];
    for (i, b) in args.bytes().enumerate() {
        match b {
            b'[' => depth += 1,
            b']' => depth -= 1,
            b',' if depth == 0 => {
                fields.push(args[start..i].trim().to_owned());
                start = i + 1;
            }
            _ => (),
        }
    }
    if start < args.len() {
        fields.push(args[start..].trim().to_owned());
    }
    (name, fields)
}

/// Resolve nested uses of a bound parameter without rewriting substrings
/// in unrelated identifiers.
fn substitute(label: &str, sub: &HashMap<String, String>) -> String {
    if let Some(t) = sub.get(label) {
        return t.clone();
    }
    let (owner, types) = type_parts(label);
    if types.is_empty() {
        return label.into();
    }
    format!(
        "{}[{}]",
        owner,
        types
            .iter()
            .map(|ty| substitute(ty, sub))
            .collect::<Vec<_>>()
            .join(", ")
    )
}

/// Values the interpreter can retain without executing generated C. An enum
/// keeps its concrete parameters and tag so materialization preserves layout.
#[derive(Clone, Debug, PartialEq)]
pub enum Constant {
    /// Evaluation-local binding slot, resolved on every variable read.
    Location(usize),
    /// A typed borrow or owned box. None represents a zero reference.
    Pointer(Option<usize>, String),
    Int(i64),
    Integer(u128, String),
    Float(f64),
    Bool(bool),
    Str(String),
    Tuple(Vec<Constant>),
    Array(Vec<Constant>),
    Record {
        owner: String,
        types: Vec<String>,
        fields: std::collections::BTreeMap<String, Constant>,
    },
    Variant {
        owner: String,
        types: Vec<String>,
        name: String,
        tag: usize,
        fields: Vec<Constant>,
    },
    Unit,
}
impl Constant {
    /// Keep the whole concrete type when binding an aggregate as another
    /// generic argument. Member lookup still uses the outer declaration name.
    fn label(&self) -> String {
        match self {
            Self::Variant { owner, types, .. } | Self::Record { owner, types, .. }
                if !types.is_empty() =>
            {
                format!("{}[{}]", owner, types.join(", "))
            }
            Self::Array(items) => format!("Array[{}]", items[0].label()),
            _ => self.name(),
        }
    }
    fn name(&self) -> String {
        match self {
            Self::Variant { owner, .. } | Self::Record { owner, .. } => return owner.clone(),
            Self::Pointer(_, ty) => return format!("Ref[{ty}]"),
            Self::Location(_) => unreachable!("a location is read before type inspection"),
            Self::Integer(_, ty) => return ty.clone(),
            Self::Int(_) => "int",
            Self::Float(_) => "float64",
            Self::Bool(_) => "boolean",
            Self::Str(_) => "string",
            Self::Tuple(_) => "tuple",
            Self::Unit => "fn",
            Self::Array(v) => return format!("Array[{}]", v[0].name()),
        }
        .into()
    }
}
/// Decode an AST literal with the same range and encoding rules at every level.
pub fn literal(n: &AstNode) -> Res<Constant> {
    let v = n.as_literal().ok_or("Expected literal")?;
    Ok(match n.kind {
        AstKind::StringLiteral => Constant::Str(v.into()),
        AstKind::BooleanLiteral => Constant::Bool(v == "true"),
        AstKind::FloatLiteral => Constant::Float(
            v.parse::<f64>()
                .ok()
                .filter(|f| f.is_finite())
                .ok_or("Invalid float")?,
        ),
        AstKind::CharacterLiteral => {
            Constant::Int(v.chars().next().ok_or("Empty character")? as i64)
        }
        AstKind::IntLiteral | AstKind::LongLiteral => {
            let (digits, base) = if v.starts_with("0x") || v.starts_with("0X") {
                (&v[2..], 16)
            } else if v.starts_with("0b") || v.starts_with("0B") {
                (&v[2..], 2)
            } else {
                (v, 10)
            };
            if let Ok(v) = i64::from_str_radix(digits, base) {
                Constant::Int(v)
            } else {
                let bits = u128::from_str_radix(digits, base)
                    .map_err(|_| format!("Integer out of range: {v}"))?;
                Constant::Integer(
                    bits,
                    if bits <= i128::MAX as u128 {
                        "int128"
                    } else {
                        "uint128"
                    }
                    .into(),
                )
            }
        }
        _ => return Err("Not a constant literal".into()),
    })
}
/// Reject a known integer outside its destination's representable range.
pub fn check_range(i: i64, ty: &str) -> Res<()> {
    let ok = match ty {
        "int16" => i16::try_from(i).is_ok(),
        "int32" => i32::try_from(i).is_ok(),
        "byte" => u8::try_from(i).is_ok(),
        "uint16" => u16::try_from(i).is_ok(),
        "uint32" => u32::try_from(i).is_ok(),
        "uint" | "uint64" | "uint128" => i >= 0,
        _ => true,
    };
    if ok || ty.starts_with("float") {
        Ok(())
    } else {
        Err(format!("{i} outside {ty}"))
    }
}
fn check(c: &Constant, ty: &str) -> Res<()> {
    match c {
        Constant::Pointer(_, _) if ty == c.name() => Ok(()),
        Constant::Variant { .. } | Constant::Record { .. } if c.label() == ty || c.name() == ty => {
            Ok(())
        }
        Constant::Tuple(_) if ty == "tuple" => Ok(()),
        Constant::Array(v) if ty == "Array" || ty == c.name() => {
            if v.is_empty() {
                return Err("Empty array in comptime".into());
            }
            Ok(())
        }
        Constant::Unit if ty == "fn" => Ok(()),
        Constant::Integer(_, _)
            if ty.starts_with("int") || ty.starts_with("uint") || ty == "byte" =>
        {
            c.at_width(ty).map(|_| ())
        }
        Constant::Int(i) if ty.starts_with("int") || ty.starts_with("uint") || ty == "byte" => {
            check_range(*i, ty)
        }
        Constant::Float(_) if ty.starts_with("float") => Ok(()),
        Constant::Str(_) if ty == "string" => Ok(()),
        Constant::Bool(_) if ty == "boolean" => Ok(()),
        _ => Err(format!("Expected {ty} at compile time")),
    }
}
/// Evaluate one primitive operation. The caller handles short-circuiting
/// and assignment effects. Required evaluation propagates failures while
/// optional folding leaves a failing operation in its original context.
fn calc(op: AstOp, left: Option<Constant>, right: Constant) -> Res<Constant> {
    use Constant::*;
    let invalid = "Invalid constant arithmetic, division by zero or overflow";
    Ok(match (left, right) {
        (Some(Array(items)), index) if op == SubscriptGet => items
            .get(index.index()?)
            .cloned()
            .ok_or("Compile-time array index out of bounds")?,
        (a, b) if matches!(a, Some(Integer(..))) || matches!(b, Integer(..)) => {
            integer::calculate(op, a, b)?
        }
        (None, Bool(v)) if op == Not => Bool(!v),
        (None, Int(v)) if op == UnaryNegate => Int(v.checked_neg().ok_or(invalid)?),
        (None, Float(v)) if op == UnaryNegate => Float(-v),
        (Some(Int(a)), Int(b)) => match op {
            Lesser => Bool(a < b),
            Greater => Bool(a > b),
            LesserOrEqual => Bool(a <= b),
            GreaterOrEqual => Bool(a >= b),
            Equals => Bool(a == b),
            NotEquals => Bool(a != b),
            _ => Int(match op {
                Addition | AssignAdd => a.checked_add(b),
                Subtract | AssignSubtract => a.checked_sub(b),
                Multiply | AssignMultiply => a.checked_mul(b),
                Divide | AssignDivide => a.checked_div(b),
                Modulo | AssignRemainder => a.checked_rem(b),
                DivideFloor => a
                    .checked_div(b)
                    .map(|q| q - i64::from(a % b != 0 && ((a < 0) != (b < 0)))),
                And => Some(a & b),
                Or => Some(a | b),
                Xor => Some(a ^ b),
                LeftShift => u32::try_from(b).ok().and_then(|v| a.checked_shl(v)),
                RightShift => u32::try_from(b).ok().and_then(|v| a.checked_shr(v)),
                _ => None,
            }
            .ok_or(invalid)?),
        },
        (Some(Float(a)), Float(b)) => match op {
            Addition | AssignAdd => Float(a + b),
            Subtract | AssignSubtract => Float(a - b),
            Multiply | AssignMultiply => Float(a * b),
            Divide | AssignDivide if b != 0.0 => Float(a / b),
            Lesser => Bool(a < b),
            Greater => Bool(a > b),
            LesserOrEqual => Bool(a <= b),
            GreaterOrEqual => Bool(a >= b),
            Equals => Bool(a == b),
            NotEquals => Bool(a != b),
            _ => return Err(invalid.into()),
        },
        (Some(Bool(a)), Bool(b)) if op == ConditionalAnd => Bool(a && b),
        (Some(Bool(a)), Bool(b)) if op == ConditionalOr => Bool(a || b),
        (Some(a), b)
            if std::mem::discriminant(&a) == std::mem::discriminant(&b)
                && matches!(op, Equals | NotEquals) =>
        {
            Bool((a == b) == (op == Equals))
        }
        _ => return Err("Illegal constant operands".into()),
    })
}

/// Current value, write permission and declared type of one lexical binding.
type Binding = (Constant, bool, String);
type Env = HashMap<String, Binding>;
/// Identify expressions safe to inspect when tracking immutable locals.
/// This conservative test excludes calls and stores from speculative evaluation.
pub fn pure_expression(a: &AstArena, id: NodeId) -> bool {
    match &a.get(id).unwrap().value {
        AstValue::Identifier(_) | AstValue::Literal(_) => true,
        AstValue::Expression(e) => {
            !matches!(
                e.operator,
                Some(
                    InlineAssign
                        | AssignConstruct
                        | AssignAdd
                        | AssignSubtract
                        | AssignMultiply
                        | AssignDivide
                        | AssignRemainder
                        | Await
                        | ObjectReference
                        | Typecast
                        | TypeOf
                        | Typename
                        | SizeOf
                )
            ) && e.left.is_none_or(|i| pure_expression(a, i))
                && e.right.is_some_and(|i| pure_expression(a, i))
        }
        _ => false,
    }
}
/// Carry non-local control flow through nested interpreter blocks.
enum Flow {
    Next,
    Break,
    Continue,
    Return(Constant),
}
/// A candidate's local frame and the conversion count used to rank it.
struct Prepared {
    local: Env,
    generic: HashMap<String, String>,
    cost: usize,
}

/// Infer arguments through nested types, rejecting disagreement across
/// occurrences of one parameter before performing implicit conversions.
fn infer_binding(formal: &str, actual: &str, sub: &mut HashMap<String, String>) -> Res<()> {
    if let Some(bound) = sub.get_mut(formal) {
        if bound.is_empty() {
            *bound = actual.into();
        } else if bound != actual && formal != "Self" {
            return Err(format!("Conflicting types for {formal}"));
        }
        return Ok(());
    }
    let (name, parts) = type_parts(formal);
    let (other, args) = type_parts(actual);
    if name == other && parts.len() == args.len() {
        for (p, t) in parts.iter().zip(args) {
            infer_binding(p, &t, sub)?;
        }
    }
    Ok(())
}

/// Interpreter for a single required evaluation. Nested calls share the
/// back-edge budget. Depth separately guards the host's call stack.
struct Eval<'a> {
    cells: Vec<storage::Cell>,
    a: &'a AstArena,
    symbols: &'a Symbols,
    budget: usize,
    depth: usize,
}
impl<'a> Eval<'a> {
    fn node(&self, i: NodeId) -> &'a AstNode {
        self.a.get(i).unwrap()
    }
    /// Charge a function call or loop back edge against the current quota.
    fn branch(&mut self) -> Res<()> {
        self.budget = self
            .budget
            .checked_sub(1)
            .ok_or("comptime branch quota exceeded")?;
        Ok(())
    }
    /// Evaluate only the executed path. Native calls and reads of unknown
    /// runtime state are errors even when the host could perform them.
    fn expression(&mut self, env: &mut Env, id: NodeId) -> Res<Constant> {
        let n = self.node(id);
        let c = match &n.value {
            AstValue::Literal(_) => literal(n)?,
            AstValue::Identifier(_) => self.read(
                &env.get(&n.id)
                    .ok_or_else(|| format!("{} is not known at compile time", n.id))?
                    .0,
            )?,
            AstValue::Block(b)
                if matches!(n.kind, AstKind::ListLiteral | AstKind::TupleLiteral) =>
            {
                let values = b
                    .children
                    .iter()
                    .map(|&i| self.expression(env, i))
                    .collect::<Res<Vec<_>>>()?;
                if n.kind == AstKind::TupleLiteral {
                    Constant::Tuple(values)
                } else {
                    if values.is_empty() || values.iter().any(|v| v.label() != values[0].label()) {
                        return Err("Expected homogeneous compile-time array".into());
                    }
                    Constant::Array(values)
                }
            }
            AstValue::ObjectLiteral(obj) => {
                let ty = &obj
                    .data_type
                    .as_ref()
                    .ok_or("Missing record type")?
                    .typename;
                let label = if ty == "Self" {
                    self.read(&env.get("this").ok_or("Missing receiver")?.0)?
                        .label()
                } else {
                    ty.clone()
                };
                let (base, types) = type_parts(&label);
                if io_object(base) {
                    return Err("Opaque type cannot be constructed by fields".into());
                }
                let owner = self
                    .symbols
                    .type_key(n.context.unwrap_or(NULL_NODE), base)?;
                let sub = self.aggregate_bindings(&owner, &types)?;
                let class = self
                    .symbols
                    .types
                    .get(&owner)
                    .and_then(|&i| self.node(i).as_class())
                    .ok_or("Expected class")?;
                if primitive_size(&owner).is_some()
                    || matches!(owner.as_str(), "Environment" | "string")
                {
                    return Err(format!(
                        "Cannot construct {owner} by fields at compile time"
                    ));
                }
                let mut fields = std::collections::BTreeMap::new();
                for property in &obj.properties {
                    let member = class
                        .children
                        .children
                        .iter()
                        .map(|&i| self.node(i))
                        .find(|n| n.id == property.name)
                        .and_then(|n| n.as_variable())
                        .and_then(|v| v.data_type.as_ref())
                        .ok_or("Unknown record field")?;
                    let v = self.expression(env, property.value.ok_or("Missing field value")?)?;
                    let expected = substitute(&member.typename, &sub);
                    check(&v, &expected)?;
                    if fields
                        .insert(property.name.clone(), v.at_width(&expected)?)
                        .is_some()
                    {
                        return Err("Duplicate record field".into());
                    }
                }
                Constant::Record {
                    owner,
                    types,
                    fields,
                }
            }
            AstValue::MatchBody(m) => self.match_value(env, m)?,
            AstValue::PropertyReference(r) if r.is_static => {
                let head = self.node(r.head.ok_or("Missing enum type")?);
                let member = self.node(r.value.ok_or("Missing variant")?);
                let ty = head.type_operand.as_ref();
                let owner = ty
                    .map(|d| d.typename.as_str())
                    .unwrap_or(&head.id)
                    .split('[')
                    .next()
                    .unwrap();
                let types: Vec<String> = ty
                    .and_then(|d| d.template.as_ref())
                    .map(|g| g.list.iter().map(|t| t.typename.clone()).collect())
                    .unwrap_or_default();
                if owner == "Ref" && member.id == "of" {
                    let args = self.arguments(member)?;
                    let [arg] = args.as_slice() else {
                        return Err("Expected one reference initializer".into());
                    };
                    let v = self.expression(env, *arg)?;
                    let ty = types.first().cloned().unwrap_or_else(|| v.label());
                    let i = self.allocate(v, ty.clone(), true, true)?;
                    return Ok(Constant::Pointer(Some(i), ty));
                }
                if self
                    .symbols
                    .types
                    .get(owner)
                    .and_then(|&id| self.node(id).as_enum())
                    .is_none()
                {
                    return Err("Runtime-only call in comptime".into());
                }
                let fields = self
                    .arguments(member)?
                    .into_iter()
                    .map(|id| self.expression(env, id))
                    .collect::<Res<Vec<_>>>()?;
                self.variant(owner, types, &member.id, fields)?
            }
            AstValue::PropertyReference(r) if !r.is_static => {
                let value = self.expression(env, r.head.unwrap())?;
                let member = self.node(r.value.unwrap());
                match value {
                    Constant::Pointer(i, ty) if member.as_function_call().is_some() => {
                        let args = self
                            .arguments(member)?
                            .into_iter()
                            .map(|id| self.expression(env, id))
                            .collect::<Res<Vec<_>>>()?;
                        self.pointer_call(i, &ty, &member.id, &args)?
                    }
                    Constant::Variant { .. } | Constant::Record { .. }
                        if member.as_function_call().is_some() =>
                    {
                        let methods = self.symbols.candidates(&value.name(), &member.id);
                        let mutable = methods.iter().any(|&id| {
                            self.node(id)
                                .as_function()
                                .and_then(|f| f.params.first())
                                .is_some_and(|&i| self.node(i).flags & FLAG_MUTABLE != 0)
                        });
                        if mutable {
                            let index = self.borrow(env, r.head.unwrap())?;
                            if !env[&self.node(r.head.unwrap()).id].1 {
                                return Err("Expected mutable compile-time receiver".into());
                            }
                            self.call(env, member, Some(Constant::Location(index)))?
                        } else {
                            self.call(env, member, Some(value))?
                        }
                    }
                    Constant::Record { fields, .. } => fields
                        .get(&member.id)
                        .cloned()
                        .ok_or("Unknown or omitted compile-time field")?,
                    Constant::Tuple(v) => v
                        .get(
                            member
                                .id
                                .parse::<usize>()
                                .map_err(|_| "Expected tuple index")?,
                        )
                        .cloned()
                        .ok_or("Invalid tuple index")?,
                    Constant::Array(v)
                        if member.id == "size"
                            && member
                                .as_function_call()
                                .is_some_and(|c| c.arguments.is_empty()) =>
                    {
                        Constant::Int(v.len() as i64)
                    }
                    _ => return Err("Runtime-only call in comptime".into()),
                }
            }
            AstValue::Expression(e) => {
                let op = e.operator.unwrap();
                if op == Await {
                    return Err("Cannot await a runtime task at compile time".into());
                }
                let rhs = e.right.unwrap();
                if op == ObjectReference {
                    let index = self.borrow(env, rhs)?;
                    return Ok(Constant::Pointer(Some(index), self.cells[index].ty.clone()));
                }
                if matches!(op, Typename | SizeOf) {
                    let operand = &self.node(rhs).id;
                    let ty = if let Some((v, _, t)) = env.get(operand) {
                        if t.is_empty() {
                            v.name()
                        } else {
                            t.clone()
                        }
                    } else if self
                        .symbols
                        .types
                        .contains_key(operand.split('[').next().unwrap())
                    {
                        operand.clone()
                    } else {
                        return Err(format!("Unknown compile-time type {operand}"));
                    };
                    if op == Typename {
                        return Ok(Constant::Str(ty));
                    }
                    return Ok(Constant::Int(
                        primitive_size(ty.split('[').next().unwrap())
                            .ok_or("Unknown compile-time layout")?,
                    ));
                }
                let a = e.left.map(|i| self.expression(env, i)).transpose()?;
                if op == ConditionalAnd && a == Some(Constant::Bool(false))
                    || op == ConditionalOr && a == Some(Constant::Bool(true))
                {
                    return Ok(a.unwrap());
                }
                if op == Typecast {
                    let target = &self.node(rhs).id;
                    let v = a.ok_or("Missing cast operand")?;
                    if target == "string" {
                        return Ok(Constant::Str(match v {
                            Constant::Integer(bits, ty) if ty.starts_with("int") => {
                                (bits as i128).to_string()
                            }
                            Constant::Integer(bits, _) => bits.to_string(),
                            Constant::Int(i) => i.to_string(),
                            Constant::Bool(b) => b.to_string(),
                            Constant::Str(x) => x,
                            _ => return Err("Invalid compile-time string conversion".into()),
                        }));
                    }
                    check(&v, target)?;
                    return v.at_width(target);
                }
                let b = self.expression(env, rhs)?;
                let receiver = a.as_ref().unwrap_or(&b);
                if matches!(receiver, Constant::Record { .. } | Constant::Variant { .. })
                    && !matches!(op, InlineAssign | AssignConstruct)
                {
                    let arity = 1 + usize::from(a.is_some());
                    let token = op.spelling().ok_or("Unsupported compile-time operator")?;
                    let key = (receiver.name(), token.into(), arity);
                    let method = self
                        .symbols
                        .operators
                        .get(&key)
                        .ok_or_else(|| format!("Missing operator {token}"))?
                        .clone();
                    let args = if a.is_some() { vec![b.clone()] } else { vec![] };
                    return self.invoke(&method, Some(receiver.clone()), args, None);
                }
                let v = if matches!(op, InlineAssign | AssignConstruct) {
                    b
                } else {
                    calc(op, a, b)?
                };
                if matches!(
                    op,
                    InlineAssign
                        | AssignConstruct
                        | AssignAdd
                        | AssignSubtract
                        | AssignMultiply
                        | AssignDivide
                        | AssignRemainder
                ) {
                    self.assign(env, e.left.ok_or("Missing assignment target")?, v.clone())?;
                }
                v
            }
            AstValue::FunctionCall(_) if n.id == "Some" => {
                let args = self.arguments(n)?;
                let [arg] = args.as_slice() else {
                    return Err("Expected one value for Some".into());
                };
                let value = self.expression(env, *arg)?;
                self.variant("Option", vec![value.label()], "Some", vec![value])?
            }
            AstValue::FunctionCall(_) => self.call(env, n, None)?,
            _ => return Err(format!("Runtime-only expression {:?} in comptime", n.kind)),
        };
        if matches!(c,Constant::Float(f) if !f.is_finite()) {
            return Err("Non-finite comptime float".into());
        }
        Ok(c)
    }
    fn arguments(&self, n: &AstNode) -> Res<Vec<NodeId>> {
        n.as_function_call()
            .into_iter()
            .flat_map(|c| &c.arguments)
            .map(|&i| {
                self.node(i)
                    .as_identifier()
                    .and_then(|a| a.tagged)
                    .ok_or_else(|| "Missing argument".into())
            })
            .collect()
    }
    fn enum_info(&self, owner: &str) -> Res<&'a LmkEnum> {
        self.symbols
            .types
            .get(owner)
            .and_then(|&i| self.node(i).as_enum())
            .ok_or_else(|| "Runtime-only call in comptime".into())
    }
    /// Validate arity recursively. A payload such as `Option[Option[int]]`
    /// needs both concrete layouts before it can cross the staging boundary.
    fn aggregate_bindings(&self, owner: &str, types: &[String]) -> Res<HashMap<String, String>> {
        let def = self
            .symbols
            .types
            .get(owner)
            .map(|&id| self.node(id))
            .ok_or_else(|| format!("Unknown type argument {owner}"))?;
        let params = match &def.value {
            AstValue::Enum(e) => e.generic_template.as_ref(),
            AstValue::Class(c) => c.generic_template.as_ref(),
            _ => None,
        }
        .map(|g| g.list.as_slice())
        .unwrap_or_default();
        if params.len() != types.len() {
            return Err(format!(
                "Expected concrete enum argument or class type, got {owner}"
            ));
        }
        let mut result = HashMap::new();
        for (p, ty) in params.iter().zip(types) {
            let (name, children) = type_parts(ty);
            self.aggregate_bindings(name, &children)?;
            let node = self.node(p.type_data.ok_or("Missing generic parameter")?);
            self.symbols.validate_argument(self.a, node, name)?;
            result.insert(node.id.clone(), ty.clone());
        }
        Ok(result)
    }
    /// Validate constructor payloads before storing a compile-time enum value.
    fn variant(
        &self,
        owner: &str,
        types: Vec<String>,
        name: &str,
        fields: Vec<Constant>,
    ) -> Res<Constant> {
        let def = self.enum_info(owner)?;
        let sub = self.aggregate_bindings(owner, &types)?;
        let (tag, variant) = def
            .children
            .children
            .iter()
            .map(|&i| self.node(i))
            .filter(|n| n.as_enum_variant().is_some())
            .enumerate()
            .find(|(_, n)| n.id == name)
            .ok_or("Unknown enum variant")?;
        let params = &variant.as_enum_variant().unwrap().parameters;
        if params.len() != fields.len() {
            return Err("Wrong variant arity".into());
        }
        for (param, field) in params.iter().zip(&fields) {
            check(field, &substitute(&param.typename, &sub))?;
        }
        Ok(Constant::Variant {
            owner: owner.into(),
            types,
            name: name.into(),
            tag,
            fields,
        })
    }
    /// Check coverage and arity for every pattern, then evaluate the selected
    /// arm with its payload names bound in an isolated scope.
    fn match_value(&mut self, env: &mut Env, m: &LmkMatchBody) -> Res<Constant> {
        let Constant::Variant {
            owner,
            name,
            fields,
            ..
        } = self.expression(env, m.conditional.ok_or("Missing match value")?)?
        else {
            return Err("Expected a compile-time enum".into());
        };
        let mut missing = self
            .enum_info(&owner)?
            .children
            .children
            .iter()
            .filter_map(|&i| {
                let n = self.node(i);
                n.as_enum_variant().map(|v| (&n.id, v.parameters.len()))
            })
            .collect::<HashMap<_, _>>();
        let mut selected = None;
        for &(id, ref arm) in &m.entries {
            let p = self.node(id);
            let p = if let Some(r) = p.as_property_reference() {
                self.node(r.value.ok_or("Missing pattern")?)
            } else {
                p
            };
            let arity = missing
                .remove(&p.id)
                .ok_or("Unknown or repeated match pattern")?;
            let bindings = self.arguments(p)?;
            if arity != bindings.len() {
                return Err("Incorrect pattern arity".into());
            }
            if p.id == name {
                let [body] = arm.children.as_slice() else {
                    return Err("Expected a match expression arm".into());
                };
                selected = Some((bindings, *body));
            }
        }
        if !missing.is_empty() {
            return Err("Non-exhaustive match".into());
        }
        let (bindings, body) = selected.ok_or("Missing match arm")?;
        let mut local = env.clone();
        for (binding, value) in bindings.into_iter().zip(fields) {
            let key = &self.node(binding).id;
            if key != "_" {
                local.insert(key.clone(), (value, false, String::new()));
            }
        }
        self.expression(&mut local, body)
    }
    fn call(&mut self, env: &mut Env, n: &AstNode, receiver: Option<Constant>) -> Res<Constant> {
        let c = n.as_function_call().ok_or("Expected call")?;
        let args = self
            .arguments(n)?
            .into_iter()
            .map(|id| self.expression(env, id))
            .collect::<Res<Vec<_>>>()?;
        match (n.id.as_str(), args.as_slice()) {
            ("move" | "delete", [Constant::Pointer(i, ty)]) => {
                return self.pointer_call(*i, ty, &n.id, &[])
            }
            ("copy", [value]) => {
                let ty = value.label();
                let i = self.allocate(value.clone(), ty.clone(), true, true)?;
                return Ok(Constant::Pointer(Some(i), ty));
            }
            ("new", []) => {
                let ty = &c
                    .generic_template
                    .as_ref()
                    .filter(|g| g.list.len() == 1)
                    .ok_or("Expected new[T]()")?
                    .list[0]
                    .typename;
                let zero = match ty.as_str() {
                    "string" => Constant::Str(String::new()),
                    "boolean" => Constant::Bool(false),
                    "float32" | "float64" => Constant::Float(0.0),
                    _ => Constant::Int(0),
                };
                let i = self.allocate(zero, ty.clone(), true, true)?;
                return Ok(Constant::Pointer(Some(i), ty.clone()));
            }
            _ => (),
        }
        if n.id == "panic" {
            if let [Constant::Str(msg)] = args.as_slice() {
                return Err(format!("comptime panic: {msg}"));
            }
        }
        self.invoke(&n.id, receiver, args, c.generic_template.as_deref())
    }
    /// Build a candidate frame without running its body. Arguments have
    /// already been evaluated, so trying a second overload has no effects.
    fn prepare(
        &self,
        f: &LmkFunction,
        owner: &str,
        receiver: Option<&Constant>,
        args: &[Constant],
        template: Option<&GenericTemplate>,
    ) -> Res<Prepared> {
        let offset = usize::from(receiver.is_some());
        if f.params.len() != args.len() + offset {
            return Err("Wrong comptime argument count".into());
        }
        let mut local = Env::new();
        let mut generic = HashMap::new();
        if let Some(value) = receiver.cloned() {
            let p = self.node(f.params[0]);
            let mutable = p.flags & FLAG_MUTABLE != 0;
            if p.id != "this" || mutable && !matches!(value, Constant::Location(_)) {
                return Err("Expected an addressable comptime receiver".into());
            }
            let this = self.read(&value)?;
            if let Constant::Variant { types, .. } | Constant::Record { types, .. } = &this {
                generic = self.aggregate_bindings(owner, types)?;
            }
            generic.insert("Self".into(), this.label());
            local.insert("this".into(), (value, mutable, this.label()));
        }
        if let Some(g) = &f.generic_template {
            if let Some(types) = template {
                if g.list.len() != types.list.len() {
                    return Err("Wrong comptime generic arity".into());
                }
            }
            for (index, param) in g.list.iter().enumerate() {
                let key = self.node(param.type_data.ok_or("Invalid comptime generic")?);
                let explicit = template
                    .map(|g| g.list[index].typename.clone())
                    .unwrap_or_default();
                generic.insert(key.id.clone(), explicit);
            }
        }
        if template.is_some() && f.generic_template.is_none() {
            return Err("Unexpected type arguments".into());
        }
        let mut cost = 0;
        for (&i, val) in f.params.iter().skip(offset).zip(args) {
            let p = self.node(i);
            let ty = &p
                .as_variable()
                .unwrap()
                .data_type
                .as_ref()
                .ok_or("Untyped comptime parameter")?
                .typename;
            infer_binding(ty, &val.label(), &mut generic)?;
            let target = substitute(ty, &generic);
            check(val, &target)?;
            cost += usize::from(target != val.label());
            local.insert(
                p.id.clone(),
                (val.at_width(&target)?, p.flags & FLAG_MUTABLE != 0, target),
            );
        }
        if let Some(g) = &f.generic_template {
            for p in &g.list {
                let key = self.node(p.type_data.ok_or("Missing generic parameter")?);
                let ty = &generic[&key.id];
                if ty.is_empty() {
                    return Err(format!("Cannot infer {}", key.id));
                }
                self.symbols
                    .validate_argument(self.a, key, type_parts(ty).0)?;
            }
        }
        Ok(Prepared {
            local,
            generic,
            cost,
        })
    }
    /// Interpret a Landmark function in a fresh local environment. Bind its
    /// receiver and generic arguments before checking the result type.
    fn invoke(
        &mut self,
        name: &str,
        receiver: Option<Constant>,
        args: Vec<Constant>,
        template: Option<&GenericTemplate>,
    ) -> Res<Constant> {
        self.branch()?;
        if self.depth >= 64 {
            return Err("comptime recursion limit exceeded".into());
        }
        let owner = receiver
            .as_ref()
            .map(|c| self.read(c).map(|v| v.name()))
            .transpose()?
            .unwrap_or_default();
        let mut matches = Vec::new();
        let mut reason = None;
        for id in self.symbols.candidates(&owner, name) {
            let f = self.node(id).as_function().unwrap();
            match self.prepare(f, &owner, receiver.as_ref(), &args, template) {
                Ok(frame) => matches.push(((frame.cost, f.generic_template.is_some()), id, frame)),
                Err(e) => reason = Some(e),
            }
        }
        matches.sort_by_key(|v| v.0);
        let mut iter = matches.into_iter();
        let Some((
            score,
            id,
            Prepared {
                mut local, generic, ..
            },
        )) = iter.next()
        else {
            return Err(
                reason.unwrap_or_else(|| format!("Cannot select compile-time function {name}"))
            );
        };
        if iter.next().is_some_and(|other| other.0 == score) {
            return Err(format!("Ambiguous compile-time function {name}"));
        }
        let fun = self.node(id);
        if fun.flags & FLAG_EXTERNAL != 0
            || attr(fun, "intrinsic").is_some()
            || attr(fun, "native").is_some()
        {
            return Err("Runtime call in comptime".into());
        }
        let f = fun.as_function().unwrap();
        self.depth += 1;
        let flow = self.block(&mut local, &f.children)?;
        self.depth -= 1;
        let ret = &f.return_type.as_ref().unwrap().typename;
        let value = match flow {
            Flow::Return(value) => value,
            Flow::Next if ret == "fn" => Constant::Unit,
            _ => return Err("Missing compile-time return".into()),
        };
        let ty = substitute(ret, &generic);
        check(&value, &ty)?;
        value.at_width(&ty)
    }
    fn block(&mut self, env: &mut Env, b: &LmkBlock) -> Res<Flow> {
        // Restore shadows on all exits while keeping assignments to outer bindings.
        let mut shadows = vec![];
        let mut deferred = Vec::new();
        let flow = self.statements(env, b, &mut shadows, &mut deferred);
        // Evaluate the return operand first. Cleanups then see the final
        // bindings for this scope, including on break and continue paths.
        if flow.is_ok() {
            for id in deferred.into_iter().rev() {
                self.expression(env, id)?;
            }
        }
        for (name, old) in shadows.into_iter().rev() {
            if let Some(v) = old {
                env.insert(name, v);
            } else {
                env.remove(&name);
            }
        }
        flow
    }
    fn statements(
        &mut self,
        env: &mut Env,
        b: &LmkBlock,
        shadows: &mut Vec<(String, Option<Binding>)>,
        deferred: &mut Vec<NodeId>,
    ) -> Res<Flow> {
        for &i in &b.children {
            let n = self.node(i);
            match &n.value {
                AstValue::Variable(v) => {
                    let value = if let Some(expr) = v.initial_value {
                        self.expression(env, expr)?
                    } else if let Some(inner) = v
                        .data_type
                        .as_ref()
                        .and_then(|t| t.typename.strip_prefix("Ref["))
                    {
                        Constant::Pointer(None, inner.trim_end_matches(']').into())
                    } else {
                        return Err("Uninitialized comptime variable".into());
                    };
                    let ty = v
                        .data_type
                        .as_ref()
                        .map(|d| d.typename.clone())
                        .unwrap_or_default();
                    if !ty.is_empty() {
                        check(&value, &ty)?;
                    }
                    let ty = if ty.is_empty() { value.label() } else { ty };
                    let old = env.insert(
                        n.id.clone(),
                        (value.at_width(&ty)?, n.flags & FLAG_MUTABLE != 0, ty),
                    );
                    shadows.push((n.id.clone(), old));
                }
                AstValue::Directive(d) if matches!(d.kind, DirectiveKind::Defer) => {
                    deferred.push(d.arg1.ok_or("Missing deferred expression")?);
                }
                AstValue::Directive(d) => {
                    return Ok(match d.kind {
                        DirectiveKind::Return => Flow::Return(if let Some(i) = d.arg1 {
                            self.expression(env, i)?
                        } else {
                            Constant::Unit
                        }),
                        DirectiveKind::Break => Flow::Break,
                        DirectiveKind::Continue => Flow::Continue,
                        _ => return Err("Unsupported comptime directive".into()),
                    });
                }
                AstValue::Block(body) if n.kind == AstKind::CompileTime => {
                    if !matches!(self.block(env, body)?, Flow::Next) {
                        return Err("Invalid comptime control flow".into());
                    }
                }
                AstValue::Conditional(c) => {
                    let looping = matches!(n.kind, AstKind::While | AstKind::Forever);
                    loop {
                        let run = if let Some(id) = c.condition {
                            let Constant::Bool(v) = self.expression(env, id)? else {
                                return Err("Expected boolean condition".into());
                            };
                            v
                        } else {
                            true
                        };
                        let flow = if run {
                            self.block(env, &c.children)?
                        } else if let Some(other) = c.branch {
                            self.block(
                                env,
                                &LmkBlock {
                                    children: vec![other],
                                },
                            )?
                        } else {
                            break;
                        };
                        match flow {
                            Flow::Return(_) => return Ok(flow),
                            Flow::Break if looping => break,
                            Flow::Next => (),
                            Flow::Continue if looping => (),
                            _ => return Ok(flow),
                        }
                        if !looping {
                            break;
                        }
                        self.branch()?;
                    }
                }
                _ => {
                    self.expression(env, i)?;
                }
            }
        }
        Ok(Flow::Next)
    }
}
/// Evaluate one expression in a read-only snapshot of known values.
/// Each top-level request starts with a new call and loop budget.
pub fn evaluate(
    a: &AstArena,
    symbols: &Symbols,
    vars: HashMap<String, Constant>,
    id: NodeId,
) -> Res<Constant> {
    let mut env = vars
        .into_iter()
        .map(|(name, c)| (name, (c, false, String::new())))
        .collect();
    let result = Eval {
        a,
        symbols,
        cells: vec![],
        budget: 1000,
        depth: 0,
    }
    .expression(&mut env, id)?;
    result.portable()?;
    Ok(result)
}

/// The arena is in expression postorder. Only fold operations whose value and
/// type are independent of the surrounding specialization. Leave faults in
/// unselected branches to the evaluator or the checked runtime.
pub fn optimize(a: &mut AstArena, level: u8) {
    if level == 0 {
        return;
    }
    for i in 0..a.len() {
        let Some(e) = a.get(i).unwrap().as_expression() else {
            continue;
        };
        let Some(op) = e.operator else {
            continue;
        };
        // Compound assignments must still pass the mutable-place check.
        if matches!(
            op,
            AssignAdd | AssignSubtract | AssignMultiply | AssignDivide | AssignRemainder
        ) {
            continue;
        }
        let Some(rhs) = e.right.and_then(|id| literal(a.get(id)?).ok()) else {
            continue;
        };
        let lhs = match e.left.map(|id| literal(a.get(id).unwrap())).transpose() {
            Ok(v) => v,
            Err(_) => continue,
        };
        let Ok(val) = calc(op, lhs, rhs) else {
            continue;
        };
        let (kind, value) = match val {
            Constant::Int(v) => (AstKind::IntLiteral, v.to_string()),
            Constant::Bool(v) => (AstKind::BooleanLiteral, v.to_string()),
            Constant::Float(v) if level >= 2 && v.is_finite() => {
                (AstKind::FloatLiteral, v.to_string())
            }
            _ => continue,
        };
        let n = a.get_mut(i).unwrap();
        n.kind = kind;
        n.resolved_kind = kind;
        n.value = AstValue::Literal(value);
    }
}

/// Run a compile-time statement and return updated outer bindings.
/// A return, break or continue must have a target inside the interpreted code.
pub fn execute(a: &AstArena, symbols: &Symbols, mut env: Env, id: NodeId) -> Res<Env> {
    let single = LmkBlock { children: vec![id] };
    let block = a.get(id).unwrap().as_block().unwrap_or(&single);
    let mut ev = Eval {
        a,
        symbols,
        cells: vec![],
        budget: 1000,
        depth: 0,
    };
    if !matches!(ev.block(&mut env, block)?, Flow::Next) {
        return Err("Control flow cannot escape a comptime block".into());
    }
    for (value, _, _) in env.values_mut() {
        *value = ev.read(value)?;
        value.portable()?;
    }
    Ok(env)
}
/// The object and its native handles belong to the runtime. Share this list
/// between reflection, literal validation and the C ABI mapping.
pub fn io_object(name: &str) -> bool {
    matches!(
        name,
        "TcpListener"
            | "TcpConnection"
            | "UdpSocket"
            | "Datagram"
            | "PipeListener"
            | "PipeConnection"
            | "File"
            | "FileInfo"
            | "FileEvent"
            | "Terminal"
    )
}

/// Return a known host ABI width. Aggregate layouts are determined in C.
pub fn primitive_size(name: &str) -> Option<i64> {
    Some(match name {
        "boolean" | "byte" | "Unit" => 1,
        "int16" | "uint16" => 2,
        "int32" | "uint32" | "float32" => 4,
        "int" | "uint" | "float64" | "int64" | "uint64" => 8,
        "int128" | "uint128" => 16,
        name if io_object(name) => std::mem::size_of::<usize>() as i64,
        "Ref" | "any" | "ByteArray" | "Task" => std::mem::size_of::<usize>() as i64,
        _ => return None,
    })
}

/// Determine the initial specialization set for a package. A reachable body
/// requests its dependencies from the emitter as it resolves concrete calls.
/// This retains overloaded operators and callbacks even when there is no
/// direct call with their declaration name in the source.
///
/// Remaining concrete declarations still receive semantic checks. Their
/// private types, annotations, bodies and prototypes stay out of the artifact
/// unless a live specialization or global initializer references them.
pub(crate) fn declaration_plan(
    a: &AstArena,
    root: NodeId,
    app: bool,
    level: u8,
) -> (Vec<NodeId>, Vec<NodeId>) {
    let mut emit = vec![];
    let mut check = vec![];
    for &id in &a
        .get(root)
        .unwrap()
        .as_namespace()
        .unwrap()
        .children
        .children
    {
        let n = a.get(id).unwrap();
        let Some(f) = n.as_function() else { continue };
        if f.generic_template.is_some()
            || f.params
                .iter()
                .any(|&p| a.get(p).unwrap().flags & FLAG_COMPTIME != 0)
            || n.flags & (FLAG_COMPTIME | FLAG_EXTERNAL) != 0
        {
            continue;
        }
        let hook = app && matches!(n.id.as_str(), "main" | "onPanic" | "onExit");
        if level < 2 || hook || n.flags & FLAG_EXPORTED != 0 {
            emit.push(id);
        } else {
            check.push(id);
        }
    }
    (emit, check)
}

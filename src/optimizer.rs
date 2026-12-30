//! Constant evaluation is mandatory for comptime and optional for optimization.
//! Never execute native functions or read mutable runtime storage here.
mod aggregate;
mod calls;
mod drop;
mod errors;
use drop::Cleanup;
mod integer;
mod operators;
mod regions;
mod storage;
mod values;
use crate::resolver::access::Access;
use crate::semantic::{calls::Lookup, Semantics, Sub, Ty};
use crate::{
    ast::*,
    resolver::symbols::{attr, Symbols},
};
use std::collections::HashMap;
use AstOp::*;
type Res<T> = Result<T, String>;

/// Resolve target intrinsics in both interpreted and emitted expressions.
pub(crate) fn target_constant(target: crate::config::Target, op: &str) -> Option<Constant> {
    Some(match op {
        "target_os" => Constant::Str(target.os.into()),
        "target_arch" => Constant::Str(target.arch.into()),
        "target_freestanding" => Constant::Bool(target.freestanding),
        _ => return None,
    })
}

/// Values the interpreter can retain without executing generated C. An enum
/// keeps its concrete parameters and tag so materialization preserves layout.
#[derive(Clone, Debug, PartialEq)]
pub enum Constant {
    /// Evaluation-local binding slot, resolved on every variable read.
    Location(usize),
    /// Symbolic arena identity. Never serialize a compiler address.
    Context(usize),
    Address(Option<usize>),
    /// A typed borrow or owned box. None represents a zero reference.
    Pointer(Option<usize>, String),
    Int(i64),
    Integer(u128, String),
    Float(f64),
    Bool(bool),
    Str(String),
    Tuple(Vec<Constant>),
    /// Keep the element type even for empty arrays.
    Array(Vec<Constant>, Ty),
    /// Evaluation-local identities. Only materialized arrays may leave.
    ArrayView(usize, Ty),
    Callable(usize, Ty),
    /// An all-zero opaque descriptor contains no interpreter address.
    Zero(Ty),
    Float32(f32),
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
    pub(crate) fn ty(&self) -> Ty {
        Ty::from_label(&self.label())
    }

    /// Normalize numeric values to the selected type at a call or store.
    pub(crate) fn convert_to(&self, ty: &str) -> Res<Self> {
        if ty == "float32" || ty == "float64" {
            let f = match self {
                Self::Int(i) => *i as f64,
                Self::Integer(bits, t) if t.starts_with("int") => (*bits as i128) as f64,
                Self::Integer(bits, _) => *bits as f64,
                Self::Float(f) => *f,
                Self::Float32(f) => *f as f64,
                _ => return Err(format!("Expected {ty} at compile time")),
            };
            return Ok(if ty == "float32" {
                Self::Float32(f as f32)
            } else {
                Self::Float(f)
            });
        }
        check(self, ty)?;
        self.at_width(ty)
    }

    fn label(&self) -> String {
        match self {
            Self::Variant { owner, types, .. } | Self::Record { owner, types, .. }
                if !types.is_empty() =>
            {
                format!("{}[{}]", owner, types.join(", "))
            }
            Self::Array(_, ty) => format!("Array[{}]", ty.label()),
            Self::Tuple(items) => Ty("tuple".into(), items.iter().map(Self::ty).collect()).label(),
            Self::Unit => "void".into(),
            _ => self.name(),
        }
    }
    fn name(&self) -> String {
        match self {
            Self::Variant { owner, .. } | Self::Record { owner, .. } => return owner.clone(),
            Self::Pointer(_, ty) => return format!("Ref[{ty}]"),
            Self::Location(_) => unreachable!("a location is read before type inspection"),
            Self::Integer(_, ty) => return ty.clone(),
            Self::Context(_) => "Context",
            Self::Address(_) => "any",
            Self::Int(_) => "int",
            Self::Float(_) => "float64",
            Self::Bool(_) => "boolean",
            Self::Str(_) => "string",
            Self::Tuple(_) => "tuple",
            Self::Unit => "fn",
            Self::Array(_, ty) => return format!("Array[{}]", ty.label()),
            Self::Zero(ty) | Self::Callable(_, ty) => return ty.label(),
            Self::ArrayView(_, elem) => return Ty::of("Array", elem.clone()).label(),
            Self::Float32(_) => "float32",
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
    if c.label() == ty {
        return Ok(());
    }
    match c {
        Constant::Pointer(_, _) if ty == c.name() => Ok(()),
        Constant::Variant { .. } | Constant::Record { .. } if c.label() == ty || c.name() == ty => {
            Ok(())
        }
        Constant::Tuple(_) if ty == "tuple" => Ok(()),
        Constant::Array(v, _) if ty == "Array" || ty == c.name() => {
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
    // Convert operands before evaluating, as in native arithmetic. Float32
    // operations round at their declared precision after each operation.
    if matches!(right, Float(_) | Float32(_)) || matches!(left, Some(Float(_) | Float32(_))) {
        let compare = matches!(
            op,
            Equals | NotEquals | Lesser | Greater | LesserOrEqual | GreaterOrEqual
        );
        let width = if compare
            || matches!(
                op,
                AssignAdd | AssignSubtract | AssignMultiply | AssignDivide
            ) {
            left.as_ref().unwrap_or(&right).name()
        } else if matches!(right, Float(_) | Float32(_)) {
            right.name()
        } else {
            left.as_ref().unwrap().name()
        };
        let b = right.convert_to(&width)?;
        let a = left.as_ref().map(|a| a.convert_to(&width)).transpose()?;
        if width == "float32" {
            let Float32(y) = b else {
                return Err(invalid.into());
            };
            let v = match a {
                Some(Float32(x)) => match op {
                    Addition | AssignAdd => Float32(x + y),
                    Subtract | AssignSubtract => Float32(x - y),
                    Multiply | AssignMultiply => Float32(x * y),
                    Divide | AssignDivide if y != 0.0 => Float32(x / y),
                    Lesser => Bool(x < y),
                    Greater => Bool(x > y),
                    LesserOrEqual => Bool(x <= y),
                    GreaterOrEqual => Bool(x >= y),
                    Equals => Bool(x == y),
                    NotEquals => Bool(x != y),
                    _ => return Err(invalid.into()),
                },
                None if op == UnaryNegate => Float32(-y),
                _ => return Err(invalid.into()),
            };
            if matches!(v,Float32(f) if !f.is_finite()) {
                return Err("Non-finite comptime float".into());
            }
            return Ok(v);
        }
        if !matches!(left, None | Some(Float(_))) || !matches!(right, Float(_)) {
            return calc(op, a, b);
        }
    }
    Ok(match (left, right) {
        (Some(Array(items, _)), index) if op == SubscriptGet => items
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
/// Interpreter for a single required evaluation. Nested calls share the
/// back-edge budget. Depth separately guards the host's call stack.
struct Eval<'a> {
    access: Access,
    sub: Sub,
    cells: Vec<storage::Cell>,
    regions: regions::Regions,
    arrays: Vec<Vec<Constant>>,
    owners: std::collections::HashSet<usize>,
    callbacks: Vec<values::Callback>,
    raised: Option<errors::Raised>,
    return_type: Ty,
    a: &'a AstArena,
    symbols: &'a Symbols,
    budget: usize,
    storage: usize,
    depth: usize,
}
impl<'a> Eval<'a> {
    fn semantics(&self) -> Semantics<'a> {
        Semantics {
            a: self.a,
            symbols: self.symbols,
        }
    }

    fn node(&self, i: NodeId) -> &'a AstNode {
        self.a.get(i).unwrap()
    }
    /// Charge dynamic storage separately from the control-flow quota.
    fn charge_storage(&mut self, count: usize) -> Res<()> {
        self.storage = self
            .storage
            .checked_sub(count)
            .ok_or("comptime storage quota exceeded")?;
        Ok(())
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
            AstValue::Literal(text) if n.kind == AstKind::ContextLiteral => match text.as_str() {
                "__local" | "$local" => Constant::Context(self.regions.frame.local),
                "__static" | "$static" => Constant::Context(0),
                "__object" | "$object" => Constant::Context(
                    self.regions
                        .frame
                        .receiver
                        .ok_or("__object requires an enclosing receiver")?,
                ),
                _ => return Err("Invalid context literal or missing receiver".into()),
            },
            AstValue::Literal(_) => literal(n)?,
            AstValue::Function(_) => self.callback(env, id, true)?,
            AstValue::Identifier(_)
                if n.id == "None" && self.return_type.is("Option") && !env.contains_key("None") =>
            {
                self.variant(
                    "Option",
                    vec![self.return_type.1[0].label()],
                    "None",
                    vec![],
                )?
            }
            AstValue::Identifier(_) => {
                if let Some((current, _, _)) = env.get(&n.id) {
                    self.read(current)?
                } else if let [func] = self.symbols.candidates("", &n.id).as_slice() {
                    self.callback(env, *func, false)?
                } else {
                    return Err(format!("{} is not known at compile time", n.id));
                }
            }
            AstValue::Block(b)
                if matches!(n.kind, AstKind::ListLiteral | AstKind::TupleLiteral) =>
            {
                let values = b
                    .children
                    .iter()
                    .map(|&i| self.take(env, i))
                    .collect::<Res<Vec<_>>>()?;
                if n.kind == AstKind::TupleLiteral {
                    Constant::Tuple(values)
                } else {
                    if values.is_empty() || values.iter().any(|v| v.label() != values[0].label()) {
                        return Err("Expected homogeneous compile-time array".into());
                    }
                    let ty = values[0].ty();
                    self.array(values, ty)?
                }
            }
            AstValue::ObjectLiteral(_) => self.record(env, id)?,
            AstValue::MatchBody(m) => self.match_value(env, m)?,
            AstValue::PropertyReference(r) if r.is_static => self.static_member(env, r)?,
            AstValue::PropertyReference(r) if !r.is_static => {
                let value = self.expression(env, r.head.unwrap())?;
                let member = self.node(r.value.unwrap());
                match value {
                    Constant::Context(arena)
                        if member.id == "owns" && member.as_function_call().is_some() =>
                    {
                        let args = self.arguments(member)?;
                        let [arg] = args.as_slice() else {
                            return Err("Expected an address".into());
                        };
                        let Constant::Address(slot) = self.expression(env, *arg)? else {
                            return Err("Expected an address".into());
                        };
                        Constant::Bool(slot.is_some_and(|i| {
                            self.cells[i].arena == arena
                                && self.read(&Constant::Location(i)).is_ok()
                        }))
                    }
                    Constant::Pointer(i, ty) if member.as_function_call().is_some() => {
                        let args = self
                            .arguments(member)?
                            .into_iter()
                            .map(|id| {
                                if member.id == "set" {
                                    self.take(env, id)
                                } else {
                                    self.expression(env, id)
                                }
                            })
                            .collect::<Res<Vec<_>>>()?;
                        self.pointer_call(i, &ty, &member.id, &args)?
                    }
                    Constant::Variant { .. } | Constant::Record { .. }
                        if member.as_function_call().is_some() =>
                    {
                        let this = if self.addressable(env, r.head.unwrap()) {
                            Constant::Location(self.location(env, r.head.unwrap())?)
                        } else {
                            value
                        };
                        self.call(env, member, Some(this))?
                    }
                    Constant::Record { owner, fields, .. } => {
                        self.symbols
                            .field_access(self.a, &self.access, &owner, &member.id)?;
                        fields
                            .get(&member.id)
                            .cloned()
                            .ok_or("Unknown or omitted compile-time field")?
                    }
                    Constant::Tuple(v) => v
                        .get(
                            member
                                .id
                                .parse::<usize>()
                                .map_err(|_| "Expected tuple index")?,
                        )
                        .cloned()
                        .ok_or("Invalid tuple index")?,
                    Constant::ArrayView(slot, elem) if member.as_function_call().is_some() => {
                        let args = self
                            .arguments(member)?
                            .into_iter()
                            .map(|id| self.expression(env, id))
                            .collect::<Res<Vec<_>>>()?;
                        match (member.id.as_str(), args.as_slice()) {
                            ("size", []) => Constant::Int(self.arrays[slot].len() as i64),
                            ("get", [key]) => self.array_get(slot, key)?,
                            ("set", [key, item]) => {
                                let index = self.location(env, r.head.unwrap())?;
                                if !self.cells[index].writable {
                                    return Err("set needs a mutable receiver".into());
                                }
                                self.array_set(slot, key, item.clone(), &elem)?
                            }
                            _ => return Err("Invalid compile-time array method".into()),
                        }
                    }
                    Constant::Str(text) if member.id == "bytes" => {
                        let args = self.arguments(member)?;
                        let [arg] = args.as_slice() else {
                            return Err("bytes requires a Context".into());
                        };
                        let Constant::Context(arena) = self.expression(env, *arg)? else {
                            return Err("Expected a Context".into());
                        };
                        self.array_in(
                            arena,
                            text.bytes()
                                .map(|v| Constant::Integer(v as u128, "byte".into()))
                                .collect(),
                            Ty::simple("byte"),
                        )?
                    }
                    _ if member.as_function_call().is_some() => {
                        self.call(env, member, Some(value))?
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
                if matches!(op, TypeOf | Typename | SizeOf) {
                    return self.query(env, op, rhs);
                }
                return self.operator(env, e, op, rhs);
            }
            AstValue::FunctionCall(_) if n.id == "Some" => {
                let args = self.arguments(n)?;
                let [arg] = args.as_slice() else {
                    return Err("Expected one value for Some".into());
                };
                let value = self.take(env, *arg)?;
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
    /// Validate constructor payloads before storing a compile-time enum value.
    fn variant(
        &self,
        owner: &str,
        types: Vec<String>,
        name: &str,
        fields: Vec<Constant>,
    ) -> Res<Constant> {
        let t = Ty(
            owner.into(),
            types.iter().map(|v| Ty::from_label(v)).collect(),
        );
        self.symbols
            .variant_access(self.a, &self.access, owner, name)?;
        let (tag, (_, params)) = self
            .semantics()
            .variants(&t)?
            .into_iter()
            .enumerate()
            .find(|(_, v)| v.0 == name)
            .ok_or("Unknown enum variant")?;
        if fields.len() != params.len() {
            return Err("Wrong variant arity".into());
        }
        let fields = fields
            .into_iter()
            .zip(params)
            .map(|(c, t)| c.convert_to(&t.label()))
            .collect::<Res<_>>()?;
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
            self.symbols
                .variant_access(self.a, &self.access, &owner, &p.id)?;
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
        if receiver.is_none() && matches!(n.id.as_str(), "try" | "catch") {
            return self.recover(env, n);
        }
        let call = n.as_function_call().ok_or("Expected call")?;
        let callback = if receiver.is_some() {
            None
        } else if n.id.is_empty() {
            Some(self.expression(env, call.tagged.ok_or("Missing callee")?)?)
        } else {
            env.get(&n.id).map(|v| self.read(&v.0)).transpose()?
        };
        let args = self
            .arguments(n)?
            .into_iter()
            .enumerate()
            .map(|(i, id)| {
                // copy is the free-function spelling of Ref::of. Both
                // transfer a named Droppable payload into the box.
                if receiver.is_none() && callback.is_none() && n.id == "copy" && i == 1 {
                    self.take(env, id)
                } else {
                    self.expression(env, id)
                }
            })
            .collect::<Res<Vec<_>>>()?;
        if let Some(value) = callback {
            return self.apply_callback(value, args);
        }
        match (n.id.as_str(), args.as_slice()) {
            ("move", [ctx @ Constant::Context(_), Constant::Pointer(i, ty)]) => {
                return self.pointer_call(*i, ty, "move", std::slice::from_ref(ctx))
            }
            ("delete", [Constant::Pointer(i, ty)]) => return self.pointer_call(*i, ty, &n.id, &[]),
            ("copy", [Constant::Context(arena), value]) => {
                let ty = value.label();
                let i = self.boxed(*arena, value.clone(), ty.clone())?;
                return Ok(Constant::Pointer(Some(i), ty));
            }
            ("new", [Constant::Context(arena)]) => {
                let types = self.explicit(n)?;
                let [ty] = types.as_slice() else {
                    return Err("Expected new[T](context)".into());
                };
                self.semantics().owner(&Ty::of("Ref", ty.clone()))?;
                let zero = self.zero(ty)?;
                let i = self.boxed(*arena, zero, ty.label())?;
                return Ok(Constant::Pointer(Some(i), ty.label()));
            }
            _ => (),
        }
        if n.id == "panic" {
            if let [Constant::Str(msg)] = args.as_slice() {
                return Err(format!("comptime panic: {msg}"));
            }
        }
        let owner = receiver
            .as_ref()
            .map(|r| self.read(r).map(|v| v.ty()))
            .transpose()?
            .unwrap_or_default();
        self.invoke(
            &owner,
            receiver,
            Lookup::Named(&n.id, None),
            args,
            &self.explicit(n)?,
        )
    }
    fn block(&mut self, env: &mut Env, b: &LmkBlock) -> Res<Flow> {
        // Restore shadows on all exits while keeping assignments to outer bindings.
        let mut shadows = vec![];
        let mut deferred = Vec::new();
        let flow = self.statements(env, b, &mut shadows, &mut deferred);
        // Evaluate the return operand first. Cleanups then see the final
        // bindings for this scope, including on break and continue paths.
        if let Ok(Flow::Return(value)) = &flow {
            self.keep_return(value);
        }
        let flow = self.cleanup(env, deferred, flow);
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
        deferred: &mut Vec<Cleanup>,
    ) -> Res<Flow> {
        for &i in &b.children {
            let n = self.node(i);
            match &n.value {
                AstValue::Variable(v) => {
                    if n.flags & FLAG_LIFETIME != 0 {
                        let arena = self.regions.create();
                        deferred.push(Cleanup::Arena(arena));
                        let old = env.insert(
                            n.id.clone(),
                            (Constant::Context(arena), false, "Context".into()),
                        );
                        shadows.push((n.id.clone(), old));
                        continue;
                    }
                    let declared = v
                        .data_type
                        .as_ref()
                        .map(|d| self.semantics().ty(d, &self.sub))
                        .transpose()?;
                    let value = if let Some(expr) = v.initial_value {
                        self.take(env, expr)?
                    } else {
                        self.zero(declared.as_ref().ok_or("Missing variable type")?)?
                    };
                    let ty = declared.map(|t| t.label()).unwrap_or_else(|| value.label());
                    let mut value = value.convert_to(&ty)?;
                    let writable = n.flags & FLAG_MUTABLE != 0;
                    if self.semantics().needs_drop(&value.ty())? {
                        let slot = self.snapshot(value, writable)?;
                        self.owners.insert(slot);
                        deferred.push(Cleanup::Owner(slot));
                        value = Constant::Location(slot);
                    }
                    let old = env.insert(n.id.clone(), (value, writable, ty));
                    shadows.push((n.id.clone(), old));
                }
                AstValue::Directive(d) if matches!(d.kind, DirectiveKind::Defer) => {
                    deferred.push(Cleanup::Defer(d.arg1.ok_or("Missing deferred expression")?));
                }
                AstValue::Directive(d) => {
                    return Ok(match d.kind {
                        DirectiveKind::Return => Flow::Return(if let Some(i) = d.arg1 {
                            self.take(env, i)?
                        } else {
                            Constant::Unit
                        }),
                        DirectiveKind::Break => Flow::Break,
                        DirectiveKind::Continue => Flow::Continue,
                        _ => return Err("Unsupported comptime directive".into()),
                    });
                }
                AstValue::Assembly(_) => {
                    return Err("Inline assembly is runtime-only in comptime".into())
                }
                AstValue::Block(_) if n.kind == AstKind::UnsafeBlock => {
                    return Err("Unsafe blocks are runtime-only in comptime".into());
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
                    let value = self.expression(env, i)?;
                    if n.as_function_call().is_some() || n.as_object_literal().is_some() {
                        self.dispose(value)?;
                    }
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
    access: Access,
    sub: Sub,
    vars: HashMap<String, Constant>,
    id: NodeId,
) -> Res<Constant> {
    let mut env: Env = vars
        .into_iter()
        .map(|(name, c)| (name, (c, false, String::new())))
        .collect();
    let mut ev = Eval {
        a,
        access,
        sub,
        symbols,
        cells: vec![],
        regions: Default::default(),
        arrays: vec![],
        owners: Default::default(),
        callbacks: vec![],
        raised: None,
        return_type: Ty::default(),
        budget: 1000,
        storage: 1 << 20,
        depth: 0,
    };
    for (c, _, _) in env.values_mut() {
        ev.thaw(c)?;
    }
    let mut result = ev.expression(&mut env, id)?;
    ev.close_arena(1)?;
    ev.freeze(&mut result, 0, &mut (1 << 20))?;
    result.portable()?;
    Ok(result)
}

/// The arena is in expression postorder. Only fold operations whose value and
/// type are independent of the surrounding specialization. Leave faults in
/// unselected branches to the evaluator or the checked runtime.
pub fn optimize(a: &mut AstArena, symbols: &Symbols, level: u8) {
    if level == 0 {
        return;
    }
    for i in 0..a.len() {
        let node = a.get(i).unwrap();
        if node.flags & flags::OPAQUE != 0 {
            continue;
        }
        let Some(e) = node.as_expression() else {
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
        if op.spelling().is_some_and(|token| {
            symbols.has_operator(
                &lhs.as_ref().unwrap_or(&rhs).ty(),
                token,
                usize::from(lhs.is_some()) + 1,
            )
        }) {
            continue;
        }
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
pub fn execute(
    a: &AstArena,
    symbols: &Symbols,
    access: Access,
    sub: Sub,
    mut env: Env,
    id: NodeId,
) -> Res<Env> {
    let single = LmkBlock { children: vec![id] };
    let block = a.get(id).unwrap().as_block().unwrap_or(&single);
    let mut ev = Eval {
        a,
        access,
        sub,
        symbols,
        cells: vec![],
        regions: Default::default(),
        arrays: vec![],
        owners: Default::default(),
        callbacks: vec![],
        raised: None,
        return_type: Ty::default(),
        budget: 1000,
        storage: 1 << 20,
        depth: 0,
    };
    for (c, _, _) in env.values_mut() {
        ev.thaw(c)?;
    }
    if !matches!(ev.block(&mut env, block)?, Flow::Next) {
        return Err("Control flow cannot escape a comptime block".into());
    }
    ev.close_arena(1)?;
    for (value, _, _) in env.values_mut() {
        *value = ev.read(value)?;
        ev.freeze(value, 0, &mut (1 << 20))?;
        value.portable()?;
    }
    Ok(env)
}
/// Opaque snapshots share one C representation. The public types restrict
/// each accessor to the matching payload.
pub fn host_snapshot(name: &str) -> bool {
    matches!(
        name,
        "EnvironmentEntry"
            | "CpuInfo"
            | "NetworkInterface"
            | "UserInfo"
            | "GroupInfo"
            | "LoopMetrics"
            | "ResourceUsage"
    )
}

/// The object and its native handles belong to the runtime. Share this list
/// between reflection, literal validation and the C ABI mapping.
pub fn io_object(name: &str) -> bool {
    host_snapshot(name)
        || matches!(
            name,
            "Mutex"
                | "Condition"
                | "ProcessOutput"
                | "ProcessStatus"
                | "ChildProcess"
                | "ProcessInput"
                | "ProcessReader"
                | "AtomicInt"
                | "IntChannel"
                | "TaskGroup"
                | "CancellationSource"
                | "CancellationToken"
                | "Timer"
                | "TcpListener"
                | "TcpConnection"
                | "UdpSocket"
                | "Datagram"
                | "PipeListener"
                | "PipeConnection"
                | "File"
                | "DynamicLibrary"
                | "Directory"
                | "FileSystemInfo"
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
        "Context" | "Ref" | "any" | "ByteArray" | "Task" => std::mem::size_of::<usize>() as i64,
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

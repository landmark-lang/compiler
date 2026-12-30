//! Complete Landmark compile-time AST type system.
//!
//! Design choices vs. the Go implementation:
//! - `AstValue` is a proper Rust enum (no `any` / type-erasure).
//! - Nodes are stored in an `AstArena` and referenced by `NodeId`, avoiding
//!   Rc/RefCell cycles while still supporting back-references (parent /
//!   context).
//! - All flag / scope / operator values are typed Rust constants rather than
//!   untyped integer literals.

// ── Node identity ─────────────────────────────────────────────────────────────

/// Stable reference into an `AstArena`.  `NULL_NODE` is the sentinel for
/// absent pointers (replaces Go's `nil`).
pub type NodeId = usize;
pub const NULL_NODE: NodeId = usize::MAX;

// ── Node kind ─────────────────────────────────────────────────────────────────

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
#[repr(u32)]
pub enum AstKind {
    Expression = 0,
    IntLiteral = 1,
    LongLiteral = 2,
    StringLiteral = 3,
    CharacterLiteral = 4,
    BooleanLiteral = 6,
    FloatLiteral = 7,
    ListLiteral = 8,
    TupleLiteral = 9,
    ContextLiteral = 10,
    ObjectLiteral = 11,
    GenericType = 12,
    VariableDeclaration = 13,
    BaseDeclaration = 14,
    BaseImplementation = 15,
    ClassDeclaration = 16,
    EnumDeclaration = 17,
    EnumVariant = 18,
    FunctionDeclaration = 19,
    FunctionCall = 20,
    Namespace = 21,
    Identifier = 22,
    AttributeDeclaration = 23,
    Annotation = 24,
    ObjectReference = 25,
    StaticReference = 26,
    If = 27,
    Else = 28,
    When = 29,
    MatchBlock = 30,
    While = 31,
    Forever = 32,
    CompileTime = 33,
    FunctionArgument = 34,
    FunctionalType = 35,
    TupleType = 36,
    Directive = 37,
    TypeAlias = 38,
    TypeIdentifier = 39,
    /// Lexical permission for unsafe calls, with ordinary block cleanup.
    UnsafeBlock = 40,
    /// GNU assembly statement with typed Landmark operand expressions.
    Assembly = 41,
}

// ── Operator enum ─────────────────────────────────────────────────────────────

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum AstOp {
    Addition,
    Subtract,
    Divide,
    DivideFloor,
    Multiply,
    Modulo,
    UnaryNegate,
    Lesser,
    LesserOrEqual,
    Greater,
    GreaterOrEqual,
    ConditionalAnd,
    ConditionalOr,
    Equals,
    NotEquals,
    Not,
    And,
    Xor,
    Or,
    LeftShift,
    RightShift,
    InstanceOf,
    Typecast,
    TupleDereference,
    ObjectReference,
    StaticReference,
    SubscriptGet,
    SubscriptSet,
    Async,
    AsyncVoid,
    /// Suspend the current task until its operand publishes a value.
    Await,
    SizeOf,
    TypeOf,
    Typename,

    // Assignment family — carry a base op combined with the inline-assign bit.
    InlineAssign,
    AssignConstruct,
    AssignAdd,
    AssignSubtract,
    AssignMultiply,
    AssignRemainder,
    AssignDivide,
}

// ── Directive type ────────────────────────────────────────────────────────────

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum DirectiveKind {
    None = 0,
    Break = 1,
    Continue = 2,
    Return = 3,
    Defer = 4,
}

// ── Symbol type ───────────────────────────────────────────────────────────────

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
#[repr(u32)]
pub enum SymbolType {
    #[default]
    Expression = 0,
    Literal = 1,
    Identifier = 2,
    Field = 3,
    ClassFunction = 4,
    Function = 5,
    Parameter = 6,
    TypeIdentifier = 7,
}

// ── AST flags ─────────────────────────────────────────────────────────────────

pub mod flags {
    pub const UNSAFE: u32 = 1 << 29;
    pub const MUTABLE: u32 = 1 << 28;
    pub const FINAL: u32 = 1 << 27;
    pub const STATIC: u32 = 1 << 26;
    pub const LOCKED: u32 = 1 << 25;
    pub const REFERENCE: u32 = 1 << 24;
    pub const EXTERNAL: u32 = 1 << 23;
    pub const EXPORTED: u32 = 1 << 22;
    pub const COMPTIME: u32 = 1 << 21;
    /// A lexical arena owner introduced by a lifetime declaration.
    pub const LIFETIME: u32 = 1 << 20;
    pub const NATIVE: u32 = 1 << 19;
    /// Non-propagating optimizer barrier. Never treated as call permission.
    pub const OPAQUE: u32 = 1 << 18;
}

// Top-level flag constants (Go-style naming)
pub const FLAG_LIFETIME: u32 = flags::LIFETIME;
pub const FLAG_UNSAFE: u32 = flags::UNSAFE;
pub const FLAG_MUTABLE: u32 = flags::MUTABLE;
pub const FLAG_FINAL: u32 = flags::FINAL;
pub const FLAG_STATIC: u32 = flags::STATIC;
pub const FLAG_LOCKED: u32 = flags::LOCKED;
pub const FLAG_REFERENCE: u32 = flags::REFERENCE;
pub const FLAG_EXTERNAL: u32 = flags::EXTERNAL;
pub const FLAG_EXPORTED: u32 = flags::EXPORTED;
pub const FLAG_COMPTIME: u32 = flags::COMPTIME;
pub const FLAG_NATIVE: u32 = flags::NATIVE;

// ── AST scope modifiers ───────────────────────────────────────────────────────

pub mod scope {
    pub const LOCAL: u32 = 1 << 1;
    pub const DECLARED: u32 = 1 << 2;
    pub const INTERNAL: u32 = 1 << 3;
    /// Visible to every namespace in the declaring package, including its tests.
    pub const LIBRARY: u32 = 1 << 6;
    pub const EXCLUSIVE: u32 = 1 << 4;
    pub const CLASSIFIED: u32 = 1 << 5;
    pub const PUBLIC: u32 = 1 << 12;
}

// Top-level scope constants (Go-style naming, mirroring the scope module)
pub const SCOPE_LOCAL: u32 = scope::LOCAL;
pub const SCOPE_DECLARED: u32 = scope::DECLARED;
pub const SCOPE_INTERNAL: u32 = scope::INTERNAL;
pub const SCOPE_LIBRARY: u32 = scope::LIBRARY;
pub const SCOPE_EXCLUSIVE: u32 = scope::EXCLUSIVE;
pub const SCOPE_CLASSIFIED: u32 = scope::CLASSIFIED;
pub const SCOPE_PUBLIC: u32 = scope::PUBLIC;

// ── Value type constants ──────────────────────────────────────────────────────

pub const VALUE_TYPE_FUNCTIONAL: u32 = 20;
pub const VALUE_TYPE_CONCRETE: u32 = 40;
pub const VALUE_TYPE_TUPLE: u32 = 60;
pub const VALUE_TYPE_TEMPLATE: u32 = 80;
pub const VALUE_TYPE_TYPE_ALIAS: u32 = 100;

// ── Payload types ─────────────────────────────────────────────────────────────

#[derive(Debug, Clone)]
pub struct GenericTemplate {
    pub list: Vec<DataType>,
    pub unsatisfied_entries: u32,
    pub is_declaration: bool,
    pub value: String,
}

#[derive(Debug, Clone, Default)]
pub struct UnionType {
    pub types: Vec<DataType>,
    pub initialized: bool,
}

#[derive(Debug, Clone, Default)]
pub struct DataType {
    pub type_data: Option<NodeId>,
    pub typename: String,
    pub value_type: ValueType,
    pub template: Option<Box<GenericTemplate>>,
    pub is_reference_type: bool,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Default)]
pub enum ValueType {
    #[default]
    Unknown,
    Primitive,
    Object,
    Functional,
    Tuple,
    Union,
    Generic,
}

#[derive(Debug, Clone, Default)]
pub struct LmkVariable {
    pub data_type: Option<DataType>,
    pub initial_value: Option<NodeId>,
}

#[derive(Debug, Clone, Default)]
pub struct LmkIdentifier {
    pub data_type: Option<DataType>,
    pub tagged: Option<NodeId>,
}

#[derive(Debug, Clone, Default)]
pub struct LmkFunctionalType {
    pub signature: String,
    pub params: Vec<NodeId>,
    pub flags: u32,
    pub return_type: Option<DataType>,
}

#[derive(Debug, Clone, Default)]
pub struct LmkGenericType {
    pub disallow: bool,
    pub filters: Vec<NodeId>,
}

#[derive(Debug, Clone, Default)]
pub struct LmkBlock {
    pub children: Vec<NodeId>,
}

impl LmkBlock {
    pub fn new() -> Self {
        Self {
            children: Vec::with_capacity(4),
        }
    }

    pub fn add(&mut self, id: NodeId) {
        self.children.push(id);
    }
}

#[derive(Debug, Clone, Default)]
pub struct FunctionId {
    pub tag: String,
    pub signature: String,
    pub generics: Option<Box<GenericTemplate>>,
    pub is_constructor_invocation: bool,
    pub params: Vec<NodeId>,
}

#[derive(Debug, Clone, Default)]
pub struct LmkFunction {
    pub identifier: Option<FunctionId>,
    pub locals: u32,
    pub return_type: Option<DataType>,
    pub generic_template: Option<Box<GenericTemplate>>,
    pub params: Vec<NodeId>,
    pub children: LmkBlock,
}

#[derive(Debug, Clone, Default)]
pub struct LmkConditional {
    pub condition: Option<NodeId>,
    pub children: LmkBlock,
    pub branch: Option<NodeId>,
    pub label: String,
}

#[derive(Debug, Clone, Default)]
pub struct ObjectProperty {
    pub name: String,
    pub value: Option<NodeId>,
}

#[derive(Debug, Clone, Default)]
pub struct LmkObjectLiteral {
    pub data_type: Option<DataType>,
    pub properties: Vec<ObjectProperty>,
}

#[derive(Debug, Clone, Default)]
pub struct LmkFunctionCall {
    pub tagged: Option<NodeId>,
    pub function_identifier: Option<FunctionId>,
    pub data_type: Option<DataType>,
    pub generic_template: Option<Box<GenericTemplate>>,
    pub arguments: Vec<NodeId>,
}

#[derive(Debug, Clone, Default)]
pub struct LmkPropertyReference {
    pub name: String,
    pub is_static: bool,
    /// Head of this reference chain (index into arena).
    pub head: Option<NodeId>,
    pub previous: Option<NodeId>,
    pub next: Option<NodeId>,
    pub value: Option<NodeId>,
}

#[derive(Debug, Clone, Default)]
pub struct LmkBase {
    pub identifier: String,
    pub generic_template: Option<Box<GenericTemplate>>,
    pub children: LmkBlock,
}

#[derive(Debug, Clone, Default)]
pub struct LmkClass {
    pub identifier: String,
    pub implemented_base: Option<NodeId>,
    pub generic_template: Option<Box<GenericTemplate>>,
    pub children: LmkBlock,
    pub fields: u32,
    pub original: Option<NodeId>,
    pub dependencies: Vec<NodeId>,
}

#[derive(Debug, Clone, Default)]
pub struct LmkEnum {
    pub variants: u32,
    pub generic_template: Option<Box<GenericTemplate>>,
    pub children: LmkBlock,
}

#[derive(Debug, Clone, Default)]
pub struct LmkExpression {
    pub left: Option<NodeId>,
    pub right: Option<NodeId>,
    pub operator: Option<AstOp>,
    pub data_type: Option<DataType>,
}

#[derive(Debug, Clone)]
pub struct LmkDirective {
    pub arg1: Option<NodeId>,
    pub arg2: Option<NodeId>,
    pub kind: DirectiveKind,
}

#[derive(Debug, Clone, Default)]
pub struct LmkNamespace {
    /// Resolved source tree, independent of the import spelling and module alias.
    pub library_root: String,
    pub children: LmkBlock,
    pub imports: Vec<NodeId>,
    pub globals: u32,
    pub preprocessed: bool,
}

#[derive(Debug, Clone, Default)]
pub struct LmkTypeAlias {
    /// Alias arguments are bound in a fresh substitution scope at each use.
    pub generic_template: Option<Box<GenericTemplate>>,
    pub alias: String,
    pub mapping: String,
}

#[derive(Debug, Clone, Default)]
pub struct LmkBaseImplementation {
    pub class: Option<DataType>,
    pub base: Option<DataType>,
    pub children: LmkBlock,
    pub computed: bool,
}

/// An enum variant declaration (inside an `enum { … }` body).
/// Each variant may carry zero or more positional data types.
#[derive(Debug, Clone, Default)]
pub struct LmkEnumVariant {
    pub data_type: Option<DataType>,
    pub parameters: Vec<DataType>,
}

/// The body of a `match` expression or statement.
#[derive(Debug, Clone, Default)]
pub struct LmkMatchBody {
    pub is_expression: bool,
    pub conditional: Option<NodeId>,
    /// Each arm: pattern-node → block of children.
    pub entries: Vec<(NodeId, LmkBlock)>,
}

impl LmkNamespace {
    pub fn get_import<'a>(&self, arena: &'a AstArena, alias: &str) -> Option<&'a AstNode> {
        for &id in &self.imports {
            if let Some(node) = arena.get(id) {
                if node.alias == alias {
                    return Some(node);
                }
            }
        }
        None
    }
}

/// An optional symbolic name precedes the constraint and the expression.
#[derive(Debug, Clone)]
pub struct AssemblyOperand {
    pub name: Option<String>,
    pub constraint: String,
    pub expression: NodeId,
}

/// Keep basic and extended templates distinct. For example, a literal percent
/// sign must be doubled in extended assembly even with no explicit operands.
#[derive(Debug, Clone, Default)]
pub struct Assembly {
    pub template: String,
    pub extended: bool,
    pub outputs: Vec<AssemblyOperand>,
    pub inputs: Vec<AssemblyOperand>,
    pub clobbers: Vec<String>,
}

// ── AstValue — replaces Go's `any` ───────────────────────────────────────────

#[derive(Debug, Clone)]
pub enum AstValue {
    Assembly(Box<Assembly>),
    None,
    Literal(String),
    Namespace(Box<LmkNamespace>),
    Function(Box<LmkFunction>),
    Class(Box<LmkClass>),
    Base(Box<LmkBase>),
    Enum(Box<LmkEnum>),
    Variable(Box<LmkVariable>),
    Identifier(Box<LmkIdentifier>),
    Expression(Box<LmkExpression>),
    Conditional(Box<LmkConditional>),
    FunctionCall(Box<LmkFunctionCall>),
    ObjectLiteral(Box<LmkObjectLiteral>),
    Block(Box<LmkBlock>),
    FunctionalType(Box<LmkFunctionalType>),
    GenericType(Box<LmkGenericType>),
    PropertyReference(Box<LmkPropertyReference>),
    Directive(Box<LmkDirective>),
    TypeAlias(Box<LmkTypeAlias>),
    BaseImplementation(Box<LmkBaseImplementation>),
    EnumVariant(Box<LmkEnumVariant>),
    MatchBody(Box<LmkMatchBody>),
}

// ── The AST node ──────────────────────────────────────────────────────────────

#[derive(Debug, Clone)]
pub struct AstNode {
    pub attributes: Vec<(String, String)>,
    pub type_operand: Option<DataType>,
    pub source: String,
    pub line: u32,
    pub column: u32,
    pub kind: AstKind,
    pub resolved_kind: AstKind,
    pub flags: u32,
    pub scope: u32,
    pub emitted: bool,
    /// Has this node been through semantic resolution?
    pub resolved: bool,
    pub alias: String,
    pub id: String,

    /// Index of the enclosing namespace/class context.
    pub context: Option<NodeId>,
    pub parent: Option<NodeId>,
    pub symbol_type: SymbolType,
    pub value: AstValue,
    pub references: u32,
}

impl AstNode {
    pub fn is_of_kind(&self, kind: AstKind) -> bool {
        self.kind == kind || self.resolved_kind == kind
    }

    pub fn is_class_like(&self) -> bool {
        matches!(
            self.kind,
            AstKind::ClassDeclaration | AstKind::BaseDeclaration | AstKind::EnumDeclaration
        )
    }

    /// Compute the `alias` string for a newly declared symbol, mirroring
    /// `setAlias` in the Go AST.
    pub fn compute_alias(
        &self,
        context_alias: &str,
        context_kind: AstKind,
        is_static: bool,
    ) -> String {
        let separator = if context_kind == AstKind::Namespace {
            "::"
        } else if matches!(
            context_kind,
            AstKind::ClassDeclaration | AstKind::BaseDeclaration | AstKind::EnumDeclaration
        ) && !is_static
        {
            "."
        } else if matches!(
            context_kind,
            AstKind::ClassDeclaration | AstKind::BaseDeclaration | AstKind::EnumDeclaration
        ) {
            "::"
        } else {
            return format!("@{}", self.id);
        };
        format!("{}{}{}", context_alias, separator, self.id)
    }

    // ── Typed accessors (mirror Go's AsXxx methods) ───────────────────────

    pub fn as_namespace(&self) -> Option<&LmkNamespace> {
        match &self.value {
            AstValue::Namespace(ns) => Some(ns),
            _ => None,
        }
    }

    pub fn as_namespace_mut(&mut self) -> Option<&mut LmkNamespace> {
        match &mut self.value {
            AstValue::Namespace(ns) => Some(ns),
            _ => None,
        }
    }

    pub fn as_function(&self) -> Option<&LmkFunction> {
        match &self.value {
            AstValue::Function(f) => Some(f),
            _ => None,
        }
    }

    pub fn as_class(&self) -> Option<&LmkClass> {
        match &self.value {
            AstValue::Class(c) => Some(c),
            _ => None,
        }
    }

    pub fn as_base(&self) -> Option<&LmkBase> {
        match &self.value {
            AstValue::Base(b) => Some(b),
            _ => None,
        }
    }

    pub fn as_enum(&self) -> Option<&LmkEnum> {
        match &self.value {
            AstValue::Enum(e) => Some(e),
            _ => None,
        }
    }

    pub fn as_expression(&self) -> Option<&LmkExpression> {
        match &self.value {
            AstValue::Expression(e) => Some(e),
            _ => None,
        }
    }

    pub fn as_expression_mut(&mut self) -> Option<&mut LmkExpression> {
        match &mut self.value {
            AstValue::Expression(e) => Some(e),
            _ => None,
        }
    }

    pub fn as_literal(&self) -> Option<&str> {
        match &self.value {
            AstValue::Literal(s) => Some(s),
            _ => None,
        }
    }

    pub fn as_directive(&self) -> Option<&LmkDirective> {
        match &self.value {
            AstValue::Directive(d) => Some(d),
            _ => None,
        }
    }

    pub fn as_conditional(&self) -> Option<&LmkConditional> {
        match &self.value {
            AstValue::Conditional(c) => Some(c),
            _ => None,
        }
    }

    pub fn as_conditional_mut(&mut self) -> Option<&mut LmkConditional> {
        match &mut self.value {
            AstValue::Conditional(c) => Some(c),
            _ => None,
        }
    }

    pub fn as_function_call(&self) -> Option<&LmkFunctionCall> {
        match &self.value {
            AstValue::FunctionCall(f) => Some(f),
            _ => None,
        }
    }

    pub fn as_property_reference(&self) -> Option<&LmkPropertyReference> {
        match &self.value {
            AstValue::PropertyReference(r) => Some(r),
            _ => None,
        }
    }

    pub fn as_type_alias(&self) -> Option<&LmkTypeAlias> {
        match &self.value {
            AstValue::TypeAlias(t) => Some(t),
            _ => None,
        }
    }

    pub fn as_variable(&self) -> Option<&LmkVariable> {
        match &self.value {
            AstValue::Variable(v) => Some(v),
            _ => None,
        }
    }

    pub fn as_variable_mut(&mut self) -> Option<&mut LmkVariable> {
        match &mut self.value {
            AstValue::Variable(v) => Some(v),
            _ => None,
        }
    }

    pub fn as_identifier(&self) -> Option<&LmkIdentifier> {
        match &self.value {
            AstValue::Identifier(i) => Some(i),
            _ => None,
        }
    }

    pub fn as_identifier_mut(&mut self) -> Option<&mut LmkIdentifier> {
        match &mut self.value {
            AstValue::Identifier(i) => Some(i),
            _ => None,
        }
    }

    pub fn as_generic_type(&self) -> Option<&LmkGenericType> {
        match &self.value {
            AstValue::GenericType(g) => Some(g),
            _ => None,
        }
    }

    pub fn as_functional_type(&self) -> Option<&LmkFunctionalType> {
        match &self.value {
            AstValue::FunctionalType(f) => Some(f),
            _ => None,
        }
    }

    pub fn as_functional_type_mut(&mut self) -> Option<&mut LmkFunctionalType> {
        match &mut self.value {
            AstValue::FunctionalType(f) => Some(f),
            _ => None,
        }
    }

    pub fn as_object_literal(&self) -> Option<&LmkObjectLiteral> {
        match &self.value {
            AstValue::ObjectLiteral(o) => Some(o),
            _ => None,
        }
    }

    pub fn as_object_literal_mut(&mut self) -> Option<&mut LmkObjectLiteral> {
        match &mut self.value {
            AstValue::ObjectLiteral(o) => Some(o),
            _ => None,
        }
    }

    pub fn as_block(&self) -> Option<&LmkBlock> {
        match &self.value {
            AstValue::Block(b) => Some(b),
            _ => None,
        }
    }

    pub fn as_block_mut(&mut self) -> Option<&mut LmkBlock> {
        match &mut self.value {
            AstValue::Block(b) => Some(b),
            _ => None,
        }
    }

    pub fn as_base_implementation(&self) -> Option<&LmkBaseImplementation> {
        match &self.value {
            AstValue::BaseImplementation(b) => Some(b),
            _ => None,
        }
    }

    pub fn as_base_implementation_mut(&mut self) -> Option<&mut LmkBaseImplementation> {
        match &mut self.value {
            AstValue::BaseImplementation(b) => Some(b),
            _ => None,
        }
    }

    pub fn as_enum_variant(&self) -> Option<&LmkEnumVariant> {
        match &self.value {
            AstValue::EnumVariant(e) => Some(e),
            _ => None,
        }
    }

    pub fn as_enum_variant_mut(&mut self) -> Option<&mut LmkEnumVariant> {
        match &mut self.value {
            AstValue::EnumVariant(e) => Some(e),
            _ => None,
        }
    }

    pub fn as_match_body(&self) -> Option<&LmkMatchBody> {
        match &self.value {
            AstValue::MatchBody(m) => Some(m),
            _ => None,
        }
    }

    pub fn as_match_body_mut(&mut self) -> Option<&mut LmkMatchBody> {
        match &mut self.value {
            AstValue::MatchBody(m) => Some(m),
            _ => None,
        }
    }

    pub fn as_function_call_mut(&mut self) -> Option<&mut LmkFunctionCall> {
        match &mut self.value {
            AstValue::FunctionCall(f) => Some(f),
            _ => None,
        }
    }

    pub fn as_class_mut(&mut self) -> Option<&mut LmkClass> {
        match &mut self.value {
            AstValue::Class(c) => Some(c),
            _ => None,
        }
    }

    pub fn as_base_mut(&mut self) -> Option<&mut LmkBase> {
        match &mut self.value {
            AstValue::Base(b) => Some(b),
            _ => None,
        }
    }

    pub fn as_enum_mut(&mut self) -> Option<&mut LmkEnum> {
        match &mut self.value {
            AstValue::Enum(e) => Some(e),
            _ => None,
        }
    }

    pub fn as_function_mut(&mut self) -> Option<&mut LmkFunction> {
        match &mut self.value {
            AstValue::Function(f) => Some(f),
            _ => None,
        }
    }

    // ── Identifier / number type checks ──────────────────────────────────

    pub fn is_number_type(&self) -> bool {
        matches!(
            self.id.as_str(),
            "byte"
                | "int"
                | "complex"
                | "int16"
                | "int32"
                | "int64"
                | "int128"
                | "float32"
                | "float64"
                | "float128"
                | "uint"
                | "uint16"
                | "uint32"
                | "uint64"
                | "uint128"
        )
    }

    /// Returns `false` for identifiers that are reserved for well-known
    /// builtin symbols (mirrors `IsLegalIdentifier`).
    pub fn is_legal_identifier(id: &str) -> bool {
        !matches!(
            id,
            // Numeric types
            "byte" | "int" | "complex" | "int16" | "int32" | "int64" | "int128"
                | "float32" | "float64" | "float128"
                | "uint" | "uint16" | "uint32" | "uint64" | "uint128"
            // Reference / collection types
            | "boolean" | "any" | "string" | "HashTable" | "KeyPair"
                | "tuple" | "fn" | "List" | "Array"
            // Box / context types
            | "Ref" | "Context"
            // Async task abstractions
            | "Stream" | "Promise" | "Thread" | "Event"
            // Reflection types
            | "LmkSymbol" | "ByteArray" | "LmkSymbolType"
            // Standard behavior interfaces
            | "From" | "Into" | "Assignable" | "Box" | "Collection"
                | "IndexedCollection" | "Iterable" | "Sliceable"
                | "Droppable" | "ReferenceType" | "NumberType"
                | "Negatable" | "Comparable" | "Evaluatable"
            // Error handling / control-flow types
            | "Error" | "Result" | "ErrorKind" | "Never" | "Option"
            // Standard functions
            | "main" | "onPanic" | "awaitThread"
        )
    }

    /// The canonical stdlib namespace where a given builtin identifier is
    /// expected to be declared (mirrors `GetExpectedLocation`).
    pub fn expected_location(id: &str) -> &'static str {
        match id {
            // Standard behavior interfaces
            "From" | "Into" | "Assignable" | "Box" | "Droppable" | "ReferenceType"
            | "NumberType" | "Negatable" | "Comparable" | "Evaluatable" => "std::lmk::base",

            // Integer types
            "int16" | "int32" | "int64" | "int128" | "uint16" | "uint32" | "uint64" | "uint128" => {
                "std::lmk::integer"
            }

            // Floating point types
            "float32" | "float64" | "float128" => "std::lmk::float",

            // Complex numbers
            "complex" => "std::lmk::complex",

            // Collection traits
            "Collection" | "IndexedCollection" | "Sliceable" | "Sortable" | "Reducible" => {
                "std::lmk::collection"
            }

            // Core primitives
            "tuple" | "any" | "boolean" | "fn" | "Never" | "byte" | "int" | "uint" => {
                "std::lmk::core"
            }

            // Result / error types
            "Error" | "Result" | "ErrorKind" | "Option" => "std::lmk::result",

            // String type
            "string" => "std::lmk::string",

            // Map collection
            "KeyPair" => "std::collection::map",

            // Dictionary collection
            "HashTable" => "std::collection::dictionary",

            // Linear collection
            "List" => "std::collection::linear",

            // Array type
            "Array" => "std::lmk::array",

            // Memory types
            "ByteArray" | "Ref" => "std::lmk::memory",

            // Context type
            "Context" => "std::lmk::context",

            // Reflection types
            "LmkSymbol" | "LmkSymbolType" => "std::lmk::reflect",

            // Iterables
            "Iterable" | "Iterator" => "std::lmk::iterable",

            // Async stream
            "Stream" => "std::async::stream",

            // Async task
            "Promise" => "std::async::task",

            // Async thread
            "Thread" => "std::async::thread",

            // Async event
            "Event" => "std::async::event",

            // No expectation for everything else
            _ => "?????",
        }
    }
}

// ── Arena ─────────────────────────────────────────────────────────────────────

/// Flat storage for all AST nodes produced during a single compilation unit.
/// Nodes are addressed by `NodeId` (index into `nodes`).
#[derive(Debug, Default)]
pub struct AstArena {
    nodes: Vec<AstNode>,
}

impl AstArena {
    pub fn new() -> Self {
        Self {
            nodes: Vec::with_capacity(128),
        }
    }

    /// Allocate a new node and return its `NodeId`.
    pub fn alloc(&mut self, node: AstNode) -> NodeId {
        let id = self.nodes.len();
        self.nodes.push(node);
        id
    }

    pub fn get(&self, id: NodeId) -> Option<&AstNode> {
        self.nodes.get(id)
    }

    pub fn get_mut(&mut self, id: NodeId) -> Option<&mut AstNode> {
        self.nodes.get_mut(id)
    }

    pub fn len(&self) -> usize {
        self.nodes.len()
    }

    pub fn is_empty(&self) -> bool {
        self.nodes.is_empty()
    }
}

// ── Node factory — mirrors `InitAST` ─────────────────────────────────────────

impl AstArena {
    pub fn init_ast(
        &mut self,
        kind: AstKind,
        source: impl Into<String>,
        context: Option<NodeId>,
        parent: Option<NodeId>,
        line: u32,
        column: u32,
    ) -> NodeId {
        let value = default_value_for(kind);
        let source = source.into();

        let node = AstNode {
            attributes: Vec::new(),
            type_operand: None,
            source,
            line,
            column,
            kind,
            resolved_kind: kind,
            flags: 0,
            scope: 0,
            emitted: false,
            resolved: false,
            alias: String::new(),
            id: String::new(),
            context,
            parent,
            symbol_type: default_symbol_type_for(kind),
            value,
            references: 0,
        };
        self.alloc(node)
    }
}

fn default_value_for(kind: AstKind) -> AstValue {
    default_value_for_declaration(kind)
        .or_else(|| default_value_for_functional_node(kind))
        .or_else(|| default_value_for_binding_node(kind))
        .or_else(|| default_value_for_literal_or_flow(kind))
        .unwrap_or(AstValue::None)
}

fn default_value_for_declaration(kind: AstKind) -> Option<AstValue> {
    Some(match kind {
        AstKind::Namespace => AstValue::Namespace(Box::new(LmkNamespace {
            library_root: String::new(),
            children: LmkBlock::new(),
            imports: Vec::new(),
            globals: 0,
            preprocessed: false,
        })),
        AstKind::FunctionDeclaration => AstValue::Function(Box::new(LmkFunction {
            children: LmkBlock::new(),
            params: Vec::new(),
            ..Default::default()
        })),
        AstKind::ClassDeclaration => AstValue::Class(Box::new(LmkClass {
            children: LmkBlock::new(),
            dependencies: Vec::new(),
            ..Default::default()
        })),
        AstKind::BaseDeclaration => AstValue::Base(Box::new(LmkBase {
            children: LmkBlock::new(),
            ..Default::default()
        })),
        AstKind::EnumDeclaration => AstValue::Enum(Box::new(LmkEnum {
            children: LmkBlock::new(),
            ..Default::default()
        })),
        AstKind::BaseImplementation => {
            AstValue::BaseImplementation(Box::new(LmkBaseImplementation {
                children: LmkBlock::new(),
                ..Default::default()
            }))
        }
        AstKind::EnumVariant => AstValue::EnumVariant(Box::new(LmkEnumVariant {
            parameters: Vec::new(),
            ..Default::default()
        })),
        _ => return None,
    })
}

fn default_value_for_functional_node(kind: AstKind) -> Option<AstValue> {
    Some(match kind {
        AstKind::MatchBlock => AstValue::MatchBody(Box::new(LmkMatchBody {
            entries: Vec::new(),
            ..Default::default()
        })),
        AstKind::FunctionalType => AstValue::FunctionalType(Box::new(LmkFunctionalType {
            signature: "fn".to_owned(),
            params: Vec::new(),
            ..Default::default()
        })),
        AstKind::Identifier | AstKind::FunctionArgument => AstValue::Identifier(Box::default()),
        AstKind::VariableDeclaration => AstValue::Variable(Box::default()),
        AstKind::GenericType => AstValue::GenericType(Box::new(LmkGenericType {
            filters: Vec::new(),
            ..Default::default()
        })),
        AstKind::FunctionCall | AstKind::Annotation => {
            AstValue::FunctionCall(Box::new(LmkFunctionCall {
                arguments: Vec::new(),
                ..Default::default()
            }))
        }
        AstKind::Expression => AstValue::Expression(Box::default()),
        AstKind::ObjectReference | AstKind::StaticReference => {
            AstValue::PropertyReference(Box::default())
        }
        _ => return None,
    })
}

fn default_value_for_binding_node(kind: AstKind) -> Option<AstValue> {
    Some(match kind {
        AstKind::ObjectLiteral => AstValue::ObjectLiteral(Box::new(LmkObjectLiteral {
            properties: Vec::new(),
            ..Default::default()
        })),
        AstKind::TupleLiteral | AstKind::ListLiteral | AstKind::TupleType => {
            AstValue::Block(Box::new(LmkBlock::new()))
        }
        AstKind::TypeAlias => AstValue::TypeAlias(Box::default()),
        _ => return None,
    })
}

fn default_value_for_literal_or_flow(kind: AstKind) -> Option<AstValue> {
    Some(match kind {
        AstKind::IntLiteral
        | AstKind::LongLiteral
        | AstKind::FloatLiteral
        | AstKind::BooleanLiteral
        | AstKind::StringLiteral
        | AstKind::CharacterLiteral
        | AstKind::ContextLiteral => AstValue::Literal(String::new()),
        AstKind::If | AstKind::Else | AstKind::When | AstKind::While | AstKind::Forever => {
            AstValue::Conditional(Box::default())
        }
        AstKind::Directive => AstValue::Directive(Box::new(LmkDirective {
            arg1: None,
            arg2: None,
            kind: DirectiveKind::None,
        })),
        _ => return None,
    })
}

fn default_symbol_type_for(kind: AstKind) -> SymbolType {
    match kind {
        AstKind::IntLiteral
        | AstKind::LongLiteral
        | AstKind::FloatLiteral
        | AstKind::BooleanLiteral
        | AstKind::StringLiteral
        | AstKind::CharacterLiteral
        | AstKind::ContextLiteral
        | AstKind::ObjectLiteral
        | AstKind::MatchBlock => SymbolType::Literal,
        AstKind::TypeIdentifier | AstKind::TypeAlias => SymbolType::TypeIdentifier,
        AstKind::Identifier | AstKind::FunctionArgument => SymbolType::Identifier,
        _ => SymbolType::Expression,
    }
}

impl AstOp {
    /// Both execution stages use the same spellings for operator lookup.
    pub fn spelling(self) -> Option<&'static str> {
        use AstOp::*;
        Some(match self {
            UnaryNegate => "-",
            Not => "!",
            Typecast => "as",
            Addition => "+",
            Subtract => "-",
            Multiply => "*",
            Divide => "/",
            DivideFloor => "/~",
            Modulo => "%",
            Lesser => "<",
            Greater => ">",
            LesserOrEqual => "<=",
            GreaterOrEqual => ">=",
            Equals => "==",
            NotEquals => "!=",
            ConditionalAnd => "&&",
            ConditionalOr => "||",
            And => "&",
            Or => "|",
            Xor => "^",
            LeftShift => "<<",
            RightShift => ">>",
            InlineAssign => "=",
            AssignConstruct => ":=",
            AssignAdd => "+=",
            AssignSubtract => "-=",
            AssignMultiply => "*=",
            AssignDivide => "/=",
            AssignRemainder => "%=",
            SubscriptGet => "[]",
            _ => return None,
        })
    }
}

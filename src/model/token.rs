use crate::model::span::SourceSpan;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord)]
#[repr(u16)]
pub enum TokenKind {
    Eof = 0,
    Plus = 1,
    Minus = 2,
    Divide = 3,
    DivideFloor = 4,
    Multiply = 5,
    Modulus = 6,
    AssignEqual = 7,
    AssignPlus = 8,
    AssignMinus = 9,
    AssignDivide = 10,
    AssignMultiply = 11,
    AssignModulus = 12,
    AssignLabel = 13,
    Lesser = 14,
    Greater = 15,
    LesserOrEqual = 16,
    GreaterOrEqual = 17,
    LogicalEquals = 18,
    LogicalNot = 19,
    LogicalAnd = 20,
    LogicalOr = 21,
    Not = 22,
    BitwiseAnd = 23,
    BitwiseOr = 24,
    BitwiseXor = 25,
    BitwiseLShift = 26,
    BitwiseRShift = 27,
    LParen = 28,
    RParen = 29,
    LBrace = 30,
    RBrace = 31,
    LBracket = 32,
    RBracket = 33,
    Comma = 34,
    Arrow = 35,
    Semicolon = 36,
    Colon = 37,
    StaticReference = 38,
    DotClass = 39,
    Annotation = 40,
    TupleItem = 41,
    Identifier = 42,
    Implement = 43,
    For = 44,
    Let = 45,
    Function = 46,
    TypeDeclaration = 47,
    Union = 48,
    Typename = 49,
    TypeOf = 50,
    SizeOf = 51,
    InstanceOf = 52,
    Enum = 53,
    Include = 54,
    As = 55,
    External = 56,
    Unsafe = 57,
    Forever = 58,
    Break = 59,
    Match = 60,
    Continue = 61,
    While = 62,
    Return = 63,
    If = 64,
    Else = 65,
    When = 66,
    Defer = 67,
    Mutable = 68,
    Class = 69,
    Base = 70,
    Comptime = 71,
    Export = 72,
    Final = 73,
    This = 74,
    Self_ = 75,
    Super = 76,
    ScopeNamespace = 77,
    ScopeClass = 78,
    LiteralBoolean = 79,
    LiteralInt = 81,
    LiteralFloat = 82,
    LiteralString = 83,
    LiteralCharacter = 84,
    LiteralContext = 85,
    Tuple = 86,
    Reference = 87,
    Label = 88,
    GenericWildcard = 89,
    Await = 90,
}

#[derive(Debug, Clone, PartialEq, Eq, Hash)]
pub struct Token {
    pub kind: TokenKind,
    pub value: String,
    pub span: SourceSpan,
}

/// Byte offset of a token in its original UTF-8 source.
pub fn start(t: &Token) -> usize {
    t.span.start as usize
}
/// Exclusive end of a token. Source spans are inclusive except for EOF.
pub fn end(t: &Token) -> usize {
    t.span.end as usize + usize::from(t.kind != TokenKind::Eof)
}

impl Token {
    pub fn eof(span: SourceSpan) -> Self {
        Self {
            kind: TokenKind::Eof,
            value: String::new(),
            span,
        }
    }

    pub fn is_literal(&self) -> bool {
        matches!(
            self.kind,
            TokenKind::LiteralInt
                | TokenKind::LiteralFloat
                | TokenKind::LiteralString
                | TokenKind::LiteralCharacter
                | TokenKind::LiteralBoolean
                | TokenKind::LiteralContext
        )
    }

    pub fn is_binary_operator(&self) -> bool {
        matches!(
            self.kind,
            TokenKind::Plus
                | TokenKind::Minus
                | TokenKind::Divide
                | TokenKind::DivideFloor
                | TokenKind::Multiply
                | TokenKind::Modulus
                | TokenKind::AssignPlus
                | TokenKind::AssignMinus
                | TokenKind::AssignDivide
                | TokenKind::AssignMultiply
                | TokenKind::AssignModulus
                | TokenKind::As
                | TokenKind::Lesser
                | TokenKind::Greater
                | TokenKind::LesserOrEqual
                | TokenKind::GreaterOrEqual
                | TokenKind::LogicalEquals
                | TokenKind::LogicalNot
                | TokenKind::LogicalAnd
                | TokenKind::LogicalOr
        )
    }

    pub fn is_unary_operator(&self) -> bool {
        matches!(
            self.kind,
            TokenKind::Not | TokenKind::Minus | TokenKind::Await
        )
    }

    pub fn is_operator(&self) -> bool {
        self.is_binary_operator() || self.is_unary_operator()
    }

    pub fn is_identifier(&self) -> bool {
        matches!(
            self.kind,
            TokenKind::Identifier | TokenKind::This | TokenKind::TupleItem
        )
    }

    pub fn is_assignment(&self) -> bool {
        matches!(
            self.kind,
            TokenKind::AssignEqual
                | TokenKind::AssignPlus
                | TokenKind::AssignMinus
                | TokenKind::AssignDivide
                | TokenKind::AssignMultiply
                | TokenKind::AssignModulus
                | TokenKind::AssignLabel
        )
    }

    pub fn is_literal_or_identifier(&self) -> bool {
        self.is_literal() || self.kind == TokenKind::Identifier
    }
}

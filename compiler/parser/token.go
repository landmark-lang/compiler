package parser

type LmkTokenType int

const (
	TokenEof = iota
	TokenPlus
	TokenMinus
	TokenDivide
	TokenDivideFloor
	TokenMultiply
	TokenModulus
	TokenAssignEqual
	TokenAssignPlus
	TokenAssignMinus
	TokenAssignDivide
	TokenAssignMultiply
	TokenAssignModulus
	TokenAssignLabel
	TokenLesser
	TokenGreater
	TokenLesserOrEqual
	TokenGreaterOrEqual
	TokenLogicalEquals
	TokenLogicalNot
	TokenLogicalAnd
	TokenLogicalOr
	TokenNot
	TokenBitwiseAnd
	TokenBitwiseOr
	TokenBitwiseXor
	TokenBitwiseLShift
	TokenBitwiseRShift
	TokenLParen
	TokenRParen
	TokenLBrace
	TokenRBrace
	TokenLBracket
	TokenRBracket
	TokenComma
	TokenArrow
	TokenSemicolon
	TokenColon
	TokenStaticReference
	TokenDotClass
	TokenAnnotation
	TokenTupleItem
	TokenIdentifier
	TokenImplement
	TokenFor
	TokenLet
	TokenFunction
	TokenTypeId
	TokenUnion
	TokenTypename
	TokenTypeOf
	TokenSizeOf
	TokenInstanceOf
	TokenEnum
	TokenInclude
	TokenAs
	TokenExternal
	TokenUnsafe
	TokenForever
	TokenBreak
	TokenMatch
	TokenContinue
	TokenWhile
	TokenReturn
	TokenIf
	TokenElse
	TokenWhen
	TokenDefer
	TokenAsync
	TokenMutable
	TokenClass
	TokenBase
	TokenComptime
	TokenExport
	TokenThis
	TokenSelf
	TokenSuper
	TokenScopeNamespace
	TokenScopeClass
	TokenLiteralBoolean
	TokenLiteralNull
	TokenLiteralInt
	TokenLiteralFloat
	TokenLiteralString
	TokenLiteralByte
	TokenLiteralCharacter
	TokenTuple
	TokenReference
	TokenLabel
)

type LmkToken struct {
	TokenType LmkTokenType
	Value     string
	Line      uint32
	Column    uint32
}

func CreateToken(tokenType LmkTokenType, line int, column int, value string) *LmkToken {
	token := LmkToken{
		TokenType: tokenType,
		Line:      uint32(line),
		Column:    uint32(column),
		Value:     value,
	}

	return &token
}

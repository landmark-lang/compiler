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
	TokenTypeDeclaration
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
	TokenFinal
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
	TokenLiteralLifetime
	TokenTuple
	TokenReference
	TokenLabel
)

type LmkToken struct {
	TokenType LmkTokenType
	Value     string
	Line      uint32
	Column    uint32
	Start     uint32
	End       uint32
}

func CreateToken(tokenType LmkTokenType, line int, column int, value string, start uint32, end uint32) *LmkToken {
	// Allocate
	token := new(LmkToken)

	// Modify
	token.Column = uint32(column)
	token.Line = uint32(line)
	token.Value = value
	token.TokenType = tokenType
	token.Start = start
	token.End = end

	// Return
	return token
}

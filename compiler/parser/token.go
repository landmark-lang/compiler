package parser

import "fmt"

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
	TokenLiteralCharacter
	TokenLiteralContext
	TokenTuple
	TokenReference
	TokenLabel
	TokenGenericWildcard
)

var tokenTypeNames = []string{
	"end of file",
	"plus operator",
	"minus operator",
	"divide operator",
	"floor divide operator",
	"multiply operator",
	"modulus operator",
	"assign equal operator",
	"assign plus operator",
	"assign minus operator",
	"assign divide operator",
	"assign multiply operator",
	"assign modulus operator",
	"assign label operator",
	"lesser than operator",
	"greater than operator",
	"lesser or equal operator",
	"greater or equal operator",
	"logical equals operator",
	"logical not equals operator",
	"logical and operator",
	"logical or operator",
	"logical not operator",
	"bitwise and operator",
	"bitwise or operator",
	"bitwise xor operator",
	"bitwise left shift operator",
	"bitwise right shift operator",
	"left parenthesis symbol",
	"right parenthesis symbol",
	"left brace symbol",
	"right brace symbol",
	"left bracket symbol",
	"right bracket symbol",
	"comma symbol",
	"arrow symbol",
	"semicolon symbol",
	"colon symbol",
	"static property reference operator",
	"instance property operator",
	"annotation symbol",
	"tuple keyword",
	"identifier",
	"implement keyword",
	"for keyword",
	"let keyword",
	"function keyword",
	"type declaration keyword",
	"union keyword",
	"typename keyword",
	"typeof keyword",
	"sizeof keyword",
	"instanceof keyword",
	"enum keyword",
	"include keyword",
	"as keyword",
	"external keyword",
	"unsafe keyword",
	"forever keyword",
	"break keyword",
	"match keyword",
	"continue keyword",
	"while keyword",
	"return keyword",
	"if keyword",
	"else keyword",
	"when keyword",
	"defer keyword",
	"mutable keyword",
	"class keyword name",
	"base keyword",
	"comptime keyword",
	"export keyword",
	"final keyword",
	"this keyword",
	"self keyword",
	"super keyword",
	"scope namespace keyword",
	"scope class keyword",
	"literal boolean",
	"literal null",
	"literal integer",
	"literal float",
	"literal string",
	"literal character",
	"literal context",
	"tuple literal",
	"reference operator for function parameters",
	"label identifier",
	"generic wildcard for generics templates",
}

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

func (token *LmkToken) IsLiteral() bool {
	return token.TokenType == TokenLiteralInt ||
		token.TokenType == TokenLiteralFloat ||
		token.TokenType == TokenLiteralString ||
		token.TokenType == TokenLiteralCharacter ||
		token.TokenType == TokenLiteralBoolean ||
		token.TokenType == TokenLiteralNull ||
		token.TokenType == TokenLiteralContext
}

func (token *LmkToken) IsBinaryOperator() bool {
	return token.TokenType == TokenPlus ||
		token.TokenType == TokenMinus ||
		token.TokenType == TokenDivide ||
		token.TokenType == TokenDivideFloor ||
		token.TokenType == TokenMultiply ||
		token.TokenType == TokenModulus ||
		token.TokenType == TokenAssignPlus ||
		token.TokenType == TokenAssignMinus ||
		token.TokenType == TokenAssignDivide ||
		token.TokenType == TokenAssignMultiply ||
		token.TokenType == TokenAssignModulus ||
		token.TokenType == TokenAs ||
		token.TokenType == TokenLesser ||
		token.TokenType == TokenGreater ||
		token.TokenType == TokenLesserOrEqual ||
		token.TokenType == TokenGreaterOrEqual ||
		token.TokenType == TokenLogicalEquals ||
		token.TokenType == TokenLogicalNot ||
		token.TokenType == TokenLogicalAnd ||
		token.TokenType == TokenLogicalOr
}

func (token *LmkToken) IsUnaryOperator() bool {
	return token.TokenType == TokenNot ||
		token.TokenType == TokenMinus
}

func (token *LmkToken) IsOperator() bool {
	return token.IsBinaryOperator() || token.IsUnaryOperator()
}

func (token *LmkToken) IsIdentifier() bool {
	return token.TokenType == TokenIdentifier ||
		token.TokenType == TokenThis ||
		token.TokenType == TokenSelf ||
		token.TokenType == TokenTupleItem
}

func (token *LmkToken) IsAssignment() bool {
	return token.TokenType == TokenAssignEqual ||
		token.TokenType == TokenAssignPlus ||
		token.TokenType == TokenAssignMinus ||
		token.TokenType == TokenAssignDivide ||
		token.TokenType == TokenAssignMultiply ||
		token.TokenType == TokenAssignModulus ||
		token.TokenType == TokenAssignLabel
}

func (token *LmkToken) IsLiteralOrIdentifier() bool {
	return token.IsLiteral() || token.TokenType == TokenIdentifier
}

func TypeNameOfTokenType(tokenType LmkTokenType) string {
	return tokenTypeNames[tokenType]
}

func (token *LmkToken) TypeName() string {
	return TypeNameOfTokenType(token.TokenType)
}

func (token *LmkToken) String() string {
	if token.Value != "" {
		return fmt.Sprintf("%s('%s') at %d:%d", token.TypeName(), token.Value, token.Line, token.Column)
	} else {
		return fmt.Sprintf("%s at %d:%d", token.TypeName(), token.Line, token.Column)
	}
}

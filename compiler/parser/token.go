package parser

type LmkTokenType int

const (
	TokenEof             = 0
	TokenPlus            = 1
	TokenMinus           = 2
	TokenDivide          = 3
	TokenDivideFloor     = 4
	TokenMultiply        = 5
	TokenModulus         = 6
	TokenAssignEqual     = 7
	TokenAssignPlus      = 8
	TokenAssignMinus     = 9
	TokenAssignDivide    = 10
	TokenAssignMultiply  = 11
	TokenAssignModulus   = 12
	TokenAssignConstruct = 13
	TokenLesser          = 14
	TokenGreater         = 15
	TokenLesserOrEqual   = 16
	TokenGreaterOrEqual  = 17
	TokenLogicalEquals   = 18
	TokenLogicalNot      = 19
	TokenLogicalAnd      = 20
	TokenLogicalOr       = 21
	TokenNot             = 22
	TokenBitwiseAnd      = 23
	TokenBitwiseOr       = 24
	TokenBitwiseXor      = 25
	TokenBitwiseLShift   = 26
	TokenBitwiseRShift   = 27
	TokenLParen          = 28
	TokenRParen          = 29
	TokenLBrace          = 30
	TokenRBrace          = 31
	TokenLBracket        = 32
	TokenRBracket        = 33
	TokenComma           = 34
	TokenArrow           = 35
	TokenSemicolon       = 36
	TokenColon           = 37
	TokenStaticReference = 38
	TokenDotClass        = 39
	TokenAnnotation      = 40
	TokenTupleItem       = 41
	TokenIdentifier      = 42
	TokenImplement       = 43
	TokenFor             = 44
	TokenLet             = 45
	TokenFunction        = 46
	TokenType            = 47
	TokenUnion           = 48
	TokenTypename        = 49
	TokenTypeOf          = 50
	TokenSizeOf          = 51
	TokenInstanceOf      = 52
	TokenEnum            = 53
	TokenInclude         = 54
	TokenAs              = 55
	TokenExternal        = 56
	TokenUnsafe          = 57
	TokenForever         = 58
	TokenBreak           = 59
	TokenMatch           = 60
	TokenContinue        = 61
	TokenWhile           = 62
	TokenReturn          = 63
	TokenIf              = 64
	TokenElse            = 65
	TokenWhen            = 66
	TokenDefer           = 67
	TokenAsync           = 68
	TokenMutable         = 69
	TokenClass           = 70
	TokenBase            = 71
	TokenComptime        = 72
	TokenExport          = 73
	TokenThis            = 74
	TokenSelf            = 75
	TokenSuper           = 76
	TokenScopeNamespace  = 77
	TokenScopeClass      = 78
	TokenLiteralBoolean  = 79
	TokenLiteralNull     = 80
	TokenLiteralInt      = 81
	TokenLiteralFloat    = 82
	TokenLiteralString   = 83
	TokenTuple           = 84
	TokenReference       = 85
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

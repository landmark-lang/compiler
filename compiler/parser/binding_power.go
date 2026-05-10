package parser

type LmkBindingPower int

type StatementHandler func(p *LmkParser) *LmkAst
type NudHandler func(parent, context *LmkAst) *LmkAst
type LedHandler func(parent, context, left *LmkAst, bp LmkBindingPower) *LmkAst

type statementLookup map[LmkTokenType]StatementHandler
type nudLookup map[LmkTokenType]NudHandler
type ledLookup map[LmkTokenType]LedHandler
type bpLookup map[LmkTokenType]LmkBindingPower

var bpLookupTable = bpLookup{}
var nudLookupTable = nudLookup{}
var ledLookupTable = ledLookup{}
var statementLookupTable = statementLookup{}

const (
	BindingPowerNone LmkBindingPower = iota
	BindingPowerAssignment
	BindingPowerLogicalOr
	BindingPowerLogicalAnd
	BindingPowerEquality
	BindingPowerRelational
	BindingPowerAdditive
	BindingPowerMultiplicative
	BindingPowerUnary
	BindingPowerPrimary
	BindingPowerTypecast
)

func (parser *LmkParser) GetBindingPower(tokenType LmkTokenType) LmkBindingPower {
	if bp, exists := bpLookupTable[tokenType]; exists {
		return bp
	}
	return BindingPowerNone
}

func (parser *LmkParser) Nud(tokenType LmkTokenType, handler NudHandler) {
	nudLookupTable[tokenType] = handler
	bpLookupTable[tokenType] = BindingPowerPrimary
}

func (parser *LmkParser) Led(tokenType LmkTokenType, handler LedHandler, power LmkBindingPower) {
	ledLookupTable[tokenType] = handler
	bpLookupTable[tokenType] = power
}

func (parser *LmkParser) Statement(tokenType LmkTokenType, handler StatementHandler, power LmkBindingPower) {
	statementLookupTable[tokenType] = handler
	bpLookupTable[tokenType] = power
}

func (parser *LmkParser) GetNud(tokenType LmkTokenType) (NudHandler, bool) {
	handler, exists := nudLookupTable[tokenType]
	return handler, exists
}

func (parser *LmkParser) GetLed(tokenType LmkTokenType) (LedHandler, bool) {
	handler, exists := ledLookupTable[tokenType]
	return handler, exists
}

func (parser *LmkParser) GetStatement(tokenType LmkTokenType) (StatementHandler, bool) {
	handler, exists := statementLookupTable[tokenType]
	return handler, exists
}

func (parser *LmkParser) createTokenLookups() {
	// First, for the assignment operators
	parser.Led(TokenAssignDivide, parser.parseAssignmentExpression, BindingPowerAssignment)
	parser.Led(TokenAssignEqual, parser.parseAssignmentExpression, BindingPowerAssignment)
	parser.Led(TokenAssignLabel, parser.parseAssignmentExpression, BindingPowerAssignment)
	parser.Led(TokenAssignMinus, parser.parseAssignmentExpression, BindingPowerAssignment)
	parser.Led(TokenAssignModulus, parser.parseAssignmentExpression, BindingPowerAssignment)
	parser.Led(TokenAssignMultiply, parser.parseAssignmentExpression, BindingPowerAssignment)
	parser.Led(TokenAssignPlus, parser.parseAssignmentExpression, BindingPowerAssignment)

	// Second, for the logical precedence
	parser.Led(TokenLogicalAnd, parser.parseBinaryExpression, BindingPowerLogicalAnd)
	parser.Led(TokenLogicalOr, parser.parseBinaryExpression, BindingPowerLogicalOr)

	// Third, for the relational operators
	parser.Led(TokenLesser, parser.parseBinaryExpression, BindingPowerRelational)
	parser.Led(TokenLesserOrEqual, parser.parseBinaryExpression, BindingPowerRelational)
	parser.Led(TokenGreater, parser.parseBinaryExpression, BindingPowerRelational)
	parser.Led(TokenGreaterOrEqual, parser.parseBinaryExpression, BindingPowerRelational)
	parser.Led(TokenLogicalEquals, parser.parseBinaryExpression, BindingPowerEquality)
	parser.Led(TokenLogicalNot, parser.parseBinaryExpression, BindingPowerEquality)
	parser.Led(TokenInstanceOf, parser.parseBinaryExpression, BindingPowerRelational)

	// Fourth, for the additive operators
	parser.Led(TokenPlus, parser.parseBinaryExpression, BindingPowerAdditive)
	parser.Led(TokenMinus, parser.parseBinaryExpression, BindingPowerAdditive)

	// Fifth, for the multiplicative operators
	parser.Led(TokenMultiply, parser.parseBinaryExpression, BindingPowerMultiplicative)
	parser.Led(TokenDivide, parser.parseBinaryExpression, BindingPowerMultiplicative)
	parser.Led(TokenDivideFloor, parser.parseBinaryExpression, BindingPowerMultiplicative)
	parser.Led(TokenModulus, parser.parseBinaryExpression, BindingPowerMultiplicative)
	parser.Led(TokenBitwiseAnd, parser.parseBinaryExpression, BindingPowerMultiplicative)
	parser.Led(TokenBitwiseOr, parser.parseBinaryExpression, BindingPowerMultiplicative)
	parser.Led(TokenBitwiseLShift, parser.parseBinaryExpression, BindingPowerMultiplicative)
	parser.Led(TokenBitwiseRShift, parser.parseBinaryExpression, BindingPowerMultiplicative)
	parser.Led(TokenBitwiseXor, parser.parseBinaryExpression, BindingPowerMultiplicative)

	// Sixth, for the unary operators
	parser.Nud(TokenTypeOf, parser.parseUnaryExpression)
	parser.Nud(TokenTypename, parser.parseUnaryExpression)
	parser.Nud(TokenSizeOf, parser.parseUnaryExpression)
	parser.Nud(TokenMinus, parser.parseUnaryExpression)
	parser.Nud(TokenNot, parser.parseUnaryExpression)
	parser.Nud(TokenReference, parser.parseUnaryExpression)

	// Seventh, for the greater expressions
	parser.Led(TokenAs, parser.parseBinaryExpression, BindingPowerTypecast)
	parser.Led(TokenDotClass, parser.parseObjectPropertyReference, BindingPowerPrimary)
}

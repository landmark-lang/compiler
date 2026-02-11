package parser

type LmkBindingPower int

type statementHandler func(p *LmkParser) *LmkAst
type nudHandler func(parent, context *LmkAst) *LmkAst
type ledHandler func(parent, context, left *LmkAst, bp LmkBindingPower) *LmkAst

type statementLookup map[LmkTokenType]statementHandler
type nudLookup map[LmkTokenType]nudHandler
type ledLookup map[LmkTokenType]ledHandler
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

func (lmkParser *LmkParser) GetBindingPower(tokenType LmkTokenType) LmkBindingPower {
	if bp, exists := bpLookupTable[tokenType]; exists {
		return bp
	}
	return BindingPowerNone
}

func (lmkParser *LmkParser) Nud(tokenType LmkTokenType, handler nudHandler) {
	nudLookupTable[tokenType] = handler
	bpLookupTable[tokenType] = BindingPowerPrimary
}

func (lmkParser *LmkParser) Led(tokenType LmkTokenType, handler ledHandler, power LmkBindingPower) {
	ledLookupTable[tokenType] = handler
	bpLookupTable[tokenType] = power
}

func (lmkParser *LmkParser) Statement(tokenType LmkTokenType, handler statementHandler, power LmkBindingPower) {
	statementLookupTable[tokenType] = handler
	bpLookupTable[tokenType] = power
}

func (lmkParser *LmkParser) GetNud(tokenType LmkTokenType) (nudHandler, bool) {
	handler, exists := nudLookupTable[tokenType]
	return handler, exists
}

func (lmkParser *LmkParser) GetLed(tokenType LmkTokenType) (ledHandler, bool) {
	handler, exists := ledLookupTable[tokenType]
	return handler, exists
}

func (lmkParser *LmkParser) GetStatement(tokenType LmkTokenType) (statementHandler, bool) {
	handler, exists := statementLookupTable[tokenType]
	return handler, exists
}

func (lmkParser *LmkParser) createTokenLookups() {
	// First, for the assignment operators
	lmkParser.Led(TokenAssignDivide, lmkParser.parseAssignmentExpression, BindingPowerAssignment)
	lmkParser.Led(TokenAssignEqual, lmkParser.parseAssignmentExpression, BindingPowerAssignment)
	lmkParser.Led(TokenAssignLabel, lmkParser.parseAssignmentExpression, BindingPowerAssignment)
	lmkParser.Led(TokenAssignMinus, lmkParser.parseAssignmentExpression, BindingPowerAssignment)
	lmkParser.Led(TokenAssignModulus, lmkParser.parseAssignmentExpression, BindingPowerAssignment)
	lmkParser.Led(TokenAssignMultiply, lmkParser.parseAssignmentExpression, BindingPowerAssignment)
	lmkParser.Led(TokenAssignPlus, lmkParser.parseAssignmentExpression, BindingPowerAssignment)

	// Second, for the logical precedence
	lmkParser.Led(TokenLogicalAnd, lmkParser.parseBinaryExpression, BindingPowerLogicalAnd)
	lmkParser.Led(TokenLogicalOr, lmkParser.parseBinaryExpression, BindingPowerLogicalOr)

	// Third, for the relational operators
	lmkParser.Led(TokenLesser, lmkParser.parseBinaryExpression, BindingPowerRelational)
	lmkParser.Led(TokenLesserOrEqual, lmkParser.parseBinaryExpression, BindingPowerRelational)
	lmkParser.Led(TokenGreater, lmkParser.parseBinaryExpression, BindingPowerRelational)
	lmkParser.Led(TokenGreaterOrEqual, lmkParser.parseBinaryExpression, BindingPowerRelational)
	lmkParser.Led(TokenLogicalEquals, lmkParser.parseBinaryExpression, BindingPowerEquality)
	lmkParser.Led(TokenLogicalNot, lmkParser.parseBinaryExpression, BindingPowerEquality)
	lmkParser.Led(TokenInstanceOf, lmkParser.parseBinaryExpression, BindingPowerRelational)

	// Fourth, for the additive operators
	lmkParser.Led(TokenPlus, lmkParser.parseBinaryExpression, BindingPowerAdditive)
	lmkParser.Led(TokenMinus, lmkParser.parseBinaryExpression, BindingPowerAdditive)

	// Fifth, for the multiplicative operators
	lmkParser.Led(TokenMultiply, lmkParser.parseBinaryExpression, BindingPowerMultiplicative)
	lmkParser.Led(TokenDivide, lmkParser.parseBinaryExpression, BindingPowerMultiplicative)
	lmkParser.Led(TokenDivideFloor, lmkParser.parseBinaryExpression, BindingPowerMultiplicative)
	lmkParser.Led(TokenModulus, lmkParser.parseBinaryExpression, BindingPowerMultiplicative)
	lmkParser.Led(TokenBitwiseAnd, lmkParser.parseBinaryExpression, BindingPowerMultiplicative)
	lmkParser.Led(TokenBitwiseOr, lmkParser.parseBinaryExpression, BindingPowerMultiplicative)
	lmkParser.Led(TokenBitwiseLShift, lmkParser.parseBinaryExpression, BindingPowerMultiplicative)
	lmkParser.Led(TokenBitwiseRShift, lmkParser.parseBinaryExpression, BindingPowerMultiplicative)
	lmkParser.Led(TokenBitwiseXor, lmkParser.parseBinaryExpression, BindingPowerMultiplicative)

	// Sixth, for the unary operators
	lmkParser.Nud(TokenTypeOf, lmkParser.parseUnaryExpression)
	lmkParser.Nud(TokenTypename, lmkParser.parseUnaryExpression)
	lmkParser.Nud(TokenSizeOf, lmkParser.parseUnaryExpression)
	lmkParser.Nud(TokenMinus, lmkParser.parseUnaryExpression)
	lmkParser.Nud(TokenNot, lmkParser.parseUnaryExpression)
	lmkParser.Nud(TokenReference, lmkParser.parseUnaryExpression)

	// Seventh, for the greater expressions
	lmkParser.Led(TokenAs, lmkParser.parseBinaryExpression, BindingPowerTypecast)
}

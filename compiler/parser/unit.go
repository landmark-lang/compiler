package parser

import "lmc/config"

func (lmkParser *LmkParser) parseUnaryExpression(parent, context *LmkAst) *LmkAst {
	token := lmkParser.next()
	lmkParser.eat(token.TokenType, "a unary operator")

	ast := InitAST(AST_Expression, context, parent, token.Line, token.Column)
	expr := ast.AsExpression()
	expr.RightHandSide = lmkParser.parseComplexExpressionUnit(parent, context)

	switch token.TokenType {
	case TokenMinus:
		expr.Operator = ASTOp_UnaryNegate
	case TokenTypeOf:
		expr.Operator = ASTOp_TypeOf
	case TokenNot:
		expr.Operator = ASTOp_Not
	case TokenReference:
		expr.Operator = ASTOp_ObjectReference
	case TokenTypename:
		expr.Operator = ASTOp_Typename
	case TokenSizeOf:
		expr.Operator = ASTOp_SizeOf
	default:
		config.PrintCompilerError(lmkParser.File, "Expected a unary operator.", int(token.Line), int(token.Column))
	}

	return ast
}

func (lmkParser *LmkParser) parseAssignmentExpression(parent, context, left *LmkAst, bp LmkBindingPower) *LmkAst {
	token := lmkParser.next()
	lmkParser.eat(token.TokenType, "an assignment operator")

	ast := InitAST(AST_Expression, context, parent, token.Line, token.Column)
	expr := ast.AsExpression()
	expr.LeftHandSide = left
	expr.RightHandSide = lmkParser.parseComplexExpressionWith(parent, context, bp)

	switch token.TokenType {
	case TokenAssignEqual:
		expr.Operator = ASTOp_InlineAssign
	case TokenAssignDivide:
		expr.Operator = ASTOp_AssignDivide
	case TokenAssignLabel:
		expr.Operator = ASTOp_AssignConstruct
	case TokenAssignMinus:
		expr.Operator = ASTOp_AssignSubtract
	case TokenAssignModulus:
		expr.Operator = ASTOp_AssignRemainder
	case TokenAssignMultiply:
		expr.Operator = ASTOp_AssignMultiply
	case TokenAssignPlus:
		expr.Operator = ASTOp_AssignAdd
	default:
		config.PrintCompilerError(lmkParser.File, "Expected an assignment operator.", int(token.Line), int(token.Column))
	}

	return ast
}

func (lmkParser *LmkParser) parseBinaryExpression(parent, context, left *LmkAst, bp LmkBindingPower) *LmkAst {
	token := lmkParser.next()
	lmkParser.eat(token.TokenType, "a binary operator")

	ast := InitAST(AST_Expression, context, parent, token.Line, token.Column)
	expr := ast.AsExpression()
	expr.LeftHandSide = left

	if token.TokenType == TokenAs || token.TokenType == TokenInstanceOf {
		expr.RightHandSide = lmkParser.parseTypeUtilization(parent, context)
	} else {
		expr.RightHandSide = lmkParser.parseExpressionWith(parent, context, bp)
	}

	switch token.TokenType {
	case TokenLogicalAnd:
		expr.Operator = ASTOp_ConditionalAnd
	case TokenLogicalOr:
		expr.Operator = ASTOp_ConditionalOr
	case TokenLesser:
		expr.Operator = ASTOp_Lesser
	case TokenLesserOrEqual:
		expr.Operator = ASTOp_LesserOrEqual
	case TokenGreater:
		expr.Operator = ASTOp_Greater
	case TokenGreaterOrEqual:
		expr.Operator = ASTOp_GreaterOrEqual
	case TokenLogicalEquals:
		expr.Operator = ASTOp_Equals
	case TokenLogicalNot:
		expr.Operator = ASTOp_NotEquals
	case TokenPlus:
		expr.Operator = ASTOp_Addition
	case TokenMinus:
		expr.Operator = ASTOp_Subtract
	case TokenMultiply:
		expr.Operator = ASTOp_Multiply
	case TokenDivide:
		expr.Operator = ASTOp_Divide
	case TokenDivideFloor:
		expr.Operator = ASTOp_DivideFloor
	case TokenModulus:
		expr.Operator = ASTOp_Modulo
	case TokenBitwiseAnd:
		expr.Operator = ASTOp_And
	case TokenBitwiseOr:
		expr.Operator = ASTOp_Or
	case TokenBitwiseLShift:
		expr.Operator = ASTOp_LeftShift
	case TokenBitwiseRShift:
		expr.Operator = ASTOp_RightShift
	case TokenBitwiseXor:
		expr.Operator = ASTOp_Xor
	case TokenAs:
		expr.Operator = ASTOp_Typecast
	case TokenInstanceOf:
		expr.Operator = ASTOp_InstanceOf
	default:
		config.PrintCompilerError(lmkParser.File, "Expected a binary operator.", int(token.Line), int(token.Column))
	}

	return ast
}

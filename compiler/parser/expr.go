package parser

import (
	"fmt"
	"lmc/config"
)

func createPropertyReference() *LmkPropertyReference {
	value := new(LmkPropertyReference)
	value.Value = nil
	return value
}

func (lmkParser *LmkParser) parseSingleIdentifier(parent *LmkAst, context *LmkAst) *LmkAst {
	// We should have our identifier.
	token := lmkParser.next()

	switch token.TokenType {
	case TokenSelf:
		lmkParser.eat(TokenSelf, "a valid identifier")
	case TokenThis:
		lmkParser.eat(TokenThis, "a valid identifier")
	default:
		lmkParser.eat(TokenIdentifier, "a valid identifier")
	}
	ast := InitAST(AST_Identifier, context, parent, token.Line, token.Column)
	ast.Id = token.Value
	ast.setAlias(parent) // TODO: Wait to see if this is actually okay.

	// Now, we begin to parse each one.
	return ast
}

func (lmkParser *LmkParser) parseIdentifierStatement(parent *LmkAst, context *LmkAst) *LmkAst {
	// We should have our identifier.
	token := lmkParser.next()
	peek := lmkParser.peek(1)

	// Create the AST.
	var ast *LmkAst = nil

	//? If this is a static reference...
	switch peek.TokenType {
	case TokenLParen:
		ast = lmkParser.parseFunctionCall(parent, context)
	case TokenStaticReference:
		ast = lmkParser.parseStaticPropertyReference(parent, context)
	case TokenLBracket:
		// We need to look ahead to determine what this is.
		offset := 2
		depth := 1
		for depth > 0 {
			spy := lmkParser.peek(offset)
			if spy.TokenType == TokenEof {
				break
			} else if spy.TokenType == TokenLBracket {
				depth++
			} else if spy.TokenType == TokenRBracket {
				depth--
			}
			offset++
		}

		// Now we inspect the token that follows the closing bracket.
		spy := lmkParser.peek(offset)

		// Decide based on the token.
		switch spy.TokenType {
		case TokenLParen:
			ast = lmkParser.parseFunctionCall(parent, context)
		case TokenStaticReference:
			ast = lmkParser.parseStaticPropertyReference(parent, context)
		default:
			// This is a subscript of a collection.
			// First, create the identifier AST (the collection).
			lmkParser.eat(TokenIdentifier, "the  identifier of the array to subscript from")
			collection := InitAST(AST_Identifier, context, parent, token.Line, token.Column)
			collection.Id = token.Value
			collection.setAlias(parent)

			// Consume the subscript.
			lmkParser.eat(TokenLBracket, "the opening bracket of a subscript")
			index := lmkParser.parseExpression(parent, context)
			lmkParser.eat(TokenRBracket, "the closing bracket of a subscript")

			// Create the subscript expression.
			subscriptAst := InitAST(AST_Expression, context, parent, token.Line, token.Column)
			subscriptExpr := subscriptAst.AsExpression()
			subscriptExpr.Operator = ASTOp_SubscriptGet
			subscriptExpr.LeftHandSide = collection
			subscriptExpr.RightHandSide = index

			token := lmkParser.next()

			//? If the next token is an assign equal to, then this is a subscript set operation instead of a get operation.
			if token.TokenType == TokenAssignEqual {
				lmkParser.eat(TokenAssignEqual, "the assign equal token '=' to signify that this is a subscript set operation")

				ast = InitAST(AST_Expression, context, parent, token.Line, token.Column)
				expr := ast.AsExpression()
				expr.Operator = ASTOp_SubscriptSet
				expr.LeftHandSide = subscriptAst
				expr.RightHandSide = lmkParser.parseExpression(parent, context)
			} else {
				ast = subscriptAst
				// lmkParser.rewind(1)
			}
		}
	default:
		ast = lmkParser.parseSingleIdentifier(parent, context)
	}

	// Return this one.
	return ast
}

func (lmkParser *LmkParser) parseSimpleLiteral(parent *LmkAst, context *LmkAst) *LmkAst {
	token := lmkParser.next()

	var ast *LmkAst = nil

	switch token.TokenType {
	case TokenLiteralInt:
		ast = InitAST(AST_IntLiteral, context, parent, token.Line, token.Column)
		ast.Value = token.Value
	case TokenLiteralFloat:
		ast = InitAST(AST_FloatLiteral, context, parent, token.Line, token.Column)
		ast.Value = token.Value
	case TokenLiteralString:
		ast = InitAST(AST_StringLiteral, context, parent, token.Line, token.Column)
		ast.Value = token.Value
	case TokenLiteralCharacter:
		ast = InitAST(AST_CharacterLiteral, context, parent, token.Line, token.Column)
		ast.Value = token.Value
	case TokenLiteralBoolean:
		ast = InitAST(AST_BooleanLiteral, context, parent, token.Line, token.Column)
		ast.Value = token.Value
	case TokenLiteralNull:
		ast = InitAST(AST_NullLiteral, context, parent, token.Line, token.Column)
		ast.Value = nil
	case TokenLiteralContext:
		ast = InitAST(AST_ContextLiteral, context, parent, token.Line, token.Column)
		ast.Value = token.Value
	default:
		config.PrintCompilerError(lmkParser.File, "Expected a literal value.", int(token.Line), int(token.Column))
	}

	lmkParser.eat(token.TokenType, "???")

	return ast
}

func (lmkParser *LmkParser) parseExpressionUnit(parent *LmkAst, context *LmkAst) *LmkAst {
	token := lmkParser.next()

	//? Only log this in debug mode.
	if config.PanicOnError == "true" {
		fmt.Printf("Parsing expression unit '%s'\n", token.String())
	}

	var ast *LmkAst = nil

	if token.TokenType == TokenLParen {
		lmkParser.eat(TokenLParen, "the opening parenthesis of a grouping expression")
		ast = lmkParser.parseExpression(parent, context)
		lmkParser.eat(TokenRParen, "the closing parenthesis of a grouping expression")
	} else if token.IsLiteral() {
		ast = lmkParser.parseSimpleLiteral(parent, context)
	} else if token.TokenType == TokenLBracket {
		ast = lmkParser.parseArrayLiteral(parent, context)
	} else if token.TokenType == TokenFunction {
		ast = lmkParser.parseFunctionLiteral(parent, context)
	} else if token.TokenType == TokenTuple {
		ast = lmkParser.parseTupleLiteral(parent, context)
	} else if token.TokenType == TokenDotClass {
		ast = lmkParser.parseObjectLiteral(parent, context)
	} else {
		ast = lmkParser.parseIdentifierStatement(parent, context)
	}

	// Look ahead.
	token = lmkParser.next()

	//? If this is a dot operator, then this is a property reference.
	if token.TokenType == TokenDotClass {
		lhs := ast
		lmkParser.eat(TokenDotClass, "the dot operator '.' to signify a property reference")

		//? If the peek is a `.`, then this is an object property reference.
		ast = InitAST(AST_ObjectReference, context, parent, token.Line, token.Column)
		ref := ast.AsPropertyReference()
		ref.Object = lhs
		ref.Value = lmkParser.parseExpressionUnit(parent, context)
		ast.ResolvedType = ref.Value.ResolvedType
	}

	return ast
}

func (lmkParser *LmkParser) parseUnaryExpression(parent, context *LmkAst) *LmkAst {
	token := lmkParser.next()
	lmkParser.eat(token.TokenType, "a unary operator")

	ast := InitAST(AST_Expression, context, parent, token.Line, token.Column)
	expr := ast.AsExpression()
	expr.RightHandSide = lmkParser.parseExpressionUnit(parent, context)

	switch token.TokenType {
	case TokenMinus:
		expr.Operator = ASTOp_UnaryNegate
	case TokenTypeOf:
		expr.Operator = ASTOp_TypeOf
	case TokenNot:
		expr.Operator = ASTOp_Not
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
	expr.RightHandSide = lmkParser.parseExpressionWith(parent, context, bp)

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

func (lmkParser *LmkParser) parseExpressionWith(parent, context *LmkAst, bp LmkBindingPower) *LmkAst {
	token := lmkParser.next()
	nudHandler, exists := nudLookupTable[token.TokenType]

	var left *LmkAst = nil

	if !exists {
		left = lmkParser.parseExpressionUnit(parent, context)
	} else {
		left = nudHandler(parent, context)
	}

	for bpLookupTable[lmkParser.next().TokenType] > bp {
		token = lmkParser.next()
		ledHandler, exists := ledLookupTable[token.TokenType]

		if !exists {
			panic(fmt.Sprintf("LED Handler expected for token %s\n", token.String()))
		}

		left = ledHandler(parent, context, left, bp)
	}

	return left
}

func (lmkParser *LmkParser) parseExpression(parent *LmkAst, context *LmkAst) *LmkAst {
	return lmkParser.parseExpressionWith(parent, context, BindingPowerNone)
}

package parser

import (
	"fmt"
	"lmc/config"
)

func (lmkParser *LmkParser) parseIdentifierInStatement(parent *LmkAst, context *LmkAst) *LmkAst {
	// We should have our identifier.
	token := lmkParser.next()
	peek := lmkParser.peek(1)

	// Create the AST.
	var ast *LmkAst = nil

	//? If this is a static reference...
	switch peek.TokenType {
	case TokenLParen:
		ast = lmkParser.parseFunctionCall(parent, context)
	case TokenLBrace:
		ast = lmkParser.parseObjectLiteral(parent, context)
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
		case TokenLBrace:
			ast = lmkParser.parseObjectLiteral(parent, context)
		default:
			// This is a subscript of a collection.
			// First, create the identifier AST (the collection).
			switch token.TokenType {
			case TokenThis:
				lmkParser.eat(TokenThis, "the identifier of the array to subscript from")
			default:
				lmkParser.eat(TokenIdentifier, "the identifier of the array to subscript from")
			}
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
		ast = lmkParser.parseIdentifierExpression(parent, context)
	}

	// Return this one.
	return ast
}

func (lmkParser *LmkParser) parseComplexExpressionUnit(parent *LmkAst, context *LmkAst) *LmkAst {
	token := lmkParser.next()

	//? Only log this in debug mode.
	if config.PanicOnError == "true" {
		fmt.Printf("Parsing complex expression unit '%s'\n", token.String())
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
	} else {
		ast = lmkParser.parseIdentifierInStatement(parent, context)
	}

	return ast
}

func (lmkParser *LmkParser) parseComplexExpressionWith(parent, context *LmkAst, bp LmkBindingPower) *LmkAst {
	token := lmkParser.next()
	nudHandler, exists := nudLookupTable[token.TokenType]

	var left *LmkAst = nil

	if !exists {
		left = lmkParser.parseComplexExpressionUnit(parent, context)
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

func (lmkParser *LmkParser) parseComplexExpression(parent, context *LmkAst) *LmkAst {
	return lmkParser.parseComplexExpressionWith(parent, context, BindingPowerNone)
}

func (lmkParser *LmkParser) parseStatement(parent *LmkAst, context *LmkAst) *LmkAst {
	ast := lmkParser.parseComplexExpression(parent, context)
	lmkParser.parseEndOfStatement()
	return ast
}

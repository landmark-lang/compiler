package parser

import (
	"fmt"
	"lmc/config"
)

func (parser *LmkParser) parseIdentifierInStatement(parent *LmkAst, context *LmkAst) *LmkAst {
	// We should have our identifier.
	token := parser.next()
	peek := parser.peek(1)

	// Create the AST.
	var ast *LmkAst = nil

	//? If this is a static reference...
	switch peek.TokenType {
	case TokenLParen:
		ast = parser.parseFunctionCall(parent, context)
	case TokenLBrace:
		ast = parser.parseObjectLiteral(parent, context)
	case TokenStaticReference:
		ast = parser.parseStaticPropertyReference(parent, context)
	case TokenLBracket:
		// We need to look ahead to determine what this is.
		offset := 2
		depth := 1
		for depth > 0 {
			spy := parser.peek(offset)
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
		spy := parser.peek(offset)

		// Decide based on the token.
		switch spy.TokenType {
		case TokenLParen:
			ast = parser.parseFunctionCall(parent, context)
		case TokenStaticReference:
			ast = parser.parseStaticPropertyReference(parent, context)
		case TokenLBrace:
			ast = parser.parseObjectLiteral(parent, context)
		default:
			// This is a subscript of a collection.
			// First, create the identifier AST (the collection).
			switch token.TokenType {
			case TokenThis:
				parser.eat(TokenThis, "the identifier of the array to subscript from")
			default:
				parser.eat(TokenIdentifier, "the identifier of the array to subscript from")
			}
			collection := InitAST(AST_Identifier, context, parent, token.Line, token.Column)
			collection.Id = token.Value
			collection.setAlias(parent)

			// Consume the subscript.
			parser.eat(TokenLBracket, "the opening bracket of a subscript")
			index := parser.parseExpression(parent, context)
			parser.eat(TokenRBracket, "the closing bracket of a subscript")

			// Create the subscript expression.
			subscriptAst := InitAST(AST_Expression, context, parent, token.Line, token.Column)
			subscriptExpr := subscriptAst.AsExpression()
			subscriptExpr.Operator = ASTOp_SubscriptGet
			subscriptExpr.LeftHandSide = collection
			subscriptExpr.RightHandSide = index

			token := parser.next()

			//? If the next token is an assign equal to, then this is a subscript set operation instead of a get operation.
			if token.TokenType == TokenAssignEqual {
				parser.eat(TokenAssignEqual, "the assign equal token '=' to signify that this is a subscript set operation")

				ast = InitAST(AST_Expression, context, parent, token.Line, token.Column)
				expr := ast.AsExpression()
				expr.Operator = ASTOp_SubscriptSet
				expr.LeftHandSide = subscriptAst
				expr.RightHandSide = parser.parseExpression(parent, context)
			} else {
				ast = subscriptAst
				// lmkParser.rewind(1)
			}
		}
	default:
		ast = parser.parseIdentifierExpression(parent, context)
	}

	// Return this one.
	return ast
}

func (parser *LmkParser) parseComplexExpressionUnit(parent *LmkAst, context *LmkAst) *LmkAst {
	token := parser.next()

	//? Only log this in debug mode.
	if config.PanicOnError == "true" {
		//fmt.Printf("Parsing complex expression unit '%s'\n", token.String())
	}

	var ast *LmkAst = nil

	if token.TokenType == TokenLParen {
		parser.eat(TokenLParen, "the opening parenthesis of a grouping expression")
		ast = parser.parseExpression(parent, context)
		parser.eat(TokenRParen, "the closing parenthesis of a grouping expression")
	} else if token.IsLiteral() {
		ast = parser.parseSimpleLiteral(parent, context)
	} else if token.TokenType == TokenLBracket {
		ast = parser.parseListLiteral(parent, context)
	} else if token.TokenType == TokenFunction {
		ast = parser.parseFunctionLiteral(parent, context)
	} else if token.TokenType == TokenTuple {
		ast = parser.parseTupleLiteral(parent, context)
	} else {
		ast = parser.parseIdentifierInStatement(parent, context)
	}

	return ast
}

func (parser *LmkParser) parseComplexExpressionWith(parent, context *LmkAst, bp LmkBindingPower) *LmkAst {
	token := parser.next()
	nudHandler, exists := nudLookupTable[token.TokenType]

	var left *LmkAst = nil

	if bp == BindingPowerNone && token.TokenType == TokenMatch {
		parser.eat(TokenMatch, "the 'match' keyword to start a match expression")
		left = InitAST(AST_MatchBlock, context, parent, token.Line, token.Column)
		match := left.AsMatchBlock()

		//? Move forward and parse the conditional.
		match.Conditional = parser.parseExpression(parent, context)
		match.IsExpression = false

		//? Move forward and parse the branches.
		parser.eat(TokenLBrace, "the opening brace '{' to denote the start of the match branches")
		token = parser.next()

		//? Continue until we reach the end.
		for token.TokenType != TokenRBrace {
			branchTag := parser.parseIdentifierExpression(parent, context)
			branch := InitBlock()

			//? Advance.
			parser.eat(TokenArrow, "the '=>' token to denote the start of a branch")
			token = parser.next()

			//? Parse the expression on the right-hand side.
			returnValue := parser.parseComplexExpression(left, context)
			branch.AddChild(returnValue)
			match.Entries[branchTag] = branch

			//? Okay then.
			if token.TokenType != TokenRBrace {
				parser.eat(TokenComma, "a comma ',' to separate the branches of this match expression")
			}

			token = parser.next()
		}

		parser.eat(TokenRBrace, "the closing brace '}' to denote the end of the match branches")
	} else if !exists {
		left = parser.parseComplexExpressionUnit(parent, context)
	} else {
		left = nudHandler(parent, context)
	}

	for bpLookupTable[parser.next().TokenType] > bp {
		token = parser.next()
		ledHandler, exists := ledLookupTable[token.TokenType]

		if !exists {
			panic(fmt.Sprintf("LED Handler expected for token %s\n", token.String()))
		}

		left = ledHandler(parent, context, left, bp)
	}

	return left
}

func (parser *LmkParser) parseComplexExpression(parent, context *LmkAst) *LmkAst {
	return parser.parseComplexExpressionWith(parent, context, BindingPowerNone)
}

func (parser *LmkParser) parseStatement(parent *LmkAst, context *LmkAst) *LmkAst {
	ast := parser.parseComplexExpression(parent, context)
	parser.parseEndOfStatement()
	return ast
}

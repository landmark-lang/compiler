package parser

func createPropertyReference(isStatic bool) *LmkPropertyReference {
	value := new(LmkPropertyReference)
	value.Head = nil
	value.Previous = nil
	value.Next = nil
	value.Value = nil
	value.IsStatic = isStatic
	return value
}

func (lmkParser *LmkParser) parseIdentifierUnit(parent *LmkAst, context *LmkAst) *LmkAst {
	// We should have our identifier.
	token := lmkParser.next()
	peek := lmkParser.peek(1)

	// Create the AST.
	var ast *LmkAst = nil

	//? If this is a function call...
	switch peek.TokenType {
	case TokenLParen:
		ast = lmkParser.parseFunctionCall(parent, context)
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
		case TokenDotClass:
			ast = lmkParser.parsePropertyReference(parent, context)
		default:
			// This is a subscript of a collection.
			// First, create the identifier AST (the collection).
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

			token = lmkParser.next()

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
	case TokenStaticReference:
		ast = lmkParser.parseStaticPropertyReference(parent, context)
	case TokenDotClass:
		ast = lmkParser.parsePropertyReference(parent, context)
	default:
		switch token.TokenType {
		case TokenSelf:
			lmkParser.eat(TokenSelf, "a valid identifier")
		case TokenThis:
			lmkParser.eat(TokenThis, "a valid identifier")
		default:
			lmkParser.eat(TokenIdentifier, "a valid identifier")
		}
		ast = InitAST(AST_Identifier, context, parent, token.Line, token.Column)
		ast.Id = token.Value
		ast.setAlias(parent) // TODO: Wait to see if this is actually okay.
	}

	// Now, we begin to parse each one.
	return ast
}

func (lmkParser *LmkParser) parseIdentifier(parent *LmkAst, context *LmkAst) *LmkAst {
	// We should have our identifier.
	peek := lmkParser.peek(1)

	// Create the AST.
	var ast *LmkAst = nil

	//? If this is a static reference...
	switch peek.TokenType {
	case TokenStaticReference:
		ast = lmkParser.parseStaticPropertyReference(parent, context)
	case TokenDotClass:
		ast = lmkParser.parsePropertyReference(parent, context)
	default:
		ast = lmkParser.parseIdentifierUnit(parent, context)
	}

	// Return this one.
	return ast
}

func (lmkParser *LmkParser) parseExpression(parent *LmkAst, context *LmkAst) *LmkAst {
	return lmkParser.parseIdentifier(parent, context)
}

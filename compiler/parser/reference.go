package parser

func (lmkParser *LmkParser) parseStaticPropertyReference(parent *LmkAst, context *LmkAst) *LmkAst {
	token := lmkParser.next()
	switch token.TokenType {
	case TokenSelf:
		lmkParser.eat(TokenSelf, "a valid identifier that denotes the name of the class that is being referenced")
	default:
		lmkParser.eat(TokenIdentifier, "a valid identifier that denotes the name of the class that is being referenced")
	}
	var object *LmkAst = nil

	//? Use this to look for an imported namespace.
	importedNamespace := context.GetGlobalVariable(token.Value)

	if importedNamespace == nil {
		lmkParser.rewind(1)
		object = lmkParser.parseTypeUtilization(parent, context)
	} else {
		variable := importedNamespace.AsVariable()
		if variable == nil || variable.InitialValue == nil || !variable.InitialValue.isOfType(AST_Namespace) {
			lmkParser.rewind(1)
			object = lmkParser.parseTypeUtilization(parent, context)
		} else {
			object = importedNamespace
		}
	}

	// Consume the static property reference token.
	lmkParser.eat(TokenStaticReference, "a static reference symbol '::' to denote that this is a static property reference")

	//? Do what is expected of us here.
	ast := InitAST(AST_StaticReference, context, parent, token.Line, token.Column)
	ref := ast.AsPropertyReference()
	ref.Object = object
	ref.Value = lmkParser.parseIdentifierExpression(ast, context)
	ast.ResolvedType = ref.Value.ResolvedType

	return ast
}

func (lmkParser *LmkParser) parseIdentifierExpression(parent *LmkAst, context *LmkAst) *LmkAst {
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
		ast = lmkParser.parseSingleIdentifier(parent, context)
	}

	// Look ahead.
	token = lmkParser.next()

	//? If this is a dot operator, then this is a property reference.
	if token.TokenType == TokenDotClass {
		ast = lmkParser.parseObjectPropertyReference(parent, context, ast)
	}

	// Return this one.
	return ast
}

func (lmkParser *LmkParser) parseObjectPropertyReference(parent, context, lhs *LmkAst) *LmkAst {
	lmkParser.eat(TokenDotClass, "the dot operator '.' to signify a property reference")

	token := lmkParser.next()

	//? If the peek is a `.`, then this is an object property reference.
	ast := InitAST(AST_ObjectReference, context, parent, token.Line, token.Column)
	ref := ast.AsPropertyReference()
	ref.Object = lhs
	ref.Value = lmkParser.parseIdentifierExpression(parent, context)
	ast.ResolvedType = ref.Value.ResolvedType
	return lhs
}

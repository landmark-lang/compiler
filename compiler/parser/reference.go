package parser

func (parser *LmkParser) parseStaticPropertyReference(parent *LmkAst, context *LmkAst) *LmkAst {
	token := parser.next()
	switch token.TokenType {
	case TokenSelf:
		parser.eat(TokenSelf, "a valid identifier that denotes the name of the class that is being referenced")
	default:
		parser.eat(TokenIdentifier, "a valid identifier that denotes the name of the class that is being referenced")
	}
	var object *LmkAst = nil

	//? Use this to look for an imported namespace.
	importedNamespace := context.GetGlobalVariable(token.Value)

	if importedNamespace == nil {
		parser.rewind(1)
		object = parser.parseTypeUtilization(parent, context)
	} else {
		variable := importedNamespace.AsVariable()
		if variable == nil || variable.InitialValue == nil || !variable.InitialValue.isOfType(AST_Namespace) {
			parser.rewind(1)
			object = parser.parseTypeUtilization(parent, context)
		} else {
			object = importedNamespace
		}
	}

	// Consume the static property reference token.
	parser.eat(TokenStaticReference, "a static reference symbol '::' to denote that this is a static property reference")

	//? Do what is expected of us here.
	ast := InitAST(AST_StaticReference, context, parent, token.Line, token.Column)
	ref := ast.AsPropertyReference()
	ref.Object = object
	ref.Value = parser.parseIdentifierExpression(ast, context)
	ast.ResolvedType = ref.Value.ResolvedType

	return ast
}

func (parser *LmkParser) parseIdentifierExpression(parent *LmkAst, context *LmkAst) *LmkAst {
	// We should have our identifier.
	token := parser.next()
	peek := parser.peek(1)

	// Create the AST.
	var ast *LmkAst = nil

	//? If this is a static reference...
	switch peek.TokenType {
	case TokenLParen:
		ast = parser.parseFunctionCall(parent, context)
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
		default:
			// This is a subscript of a collection.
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
		ast = parser.parseSingleIdentifier(parent, context)
	}

	// Look ahead.
	token = parser.next()

	//? If this is a dot operator, then this is a property reference.
	if token.TokenType == TokenDotClass {
		ast = parser.parseObjectPropertyReference(parent, context, ast)
	}

	// Return this one.
	return ast
}

func (parser *LmkParser) parseObjectPropertyReference(parent, context, lhs *LmkAst) *LmkAst {
	parser.eat(TokenDotClass, "the dot operator '.' to signify a property reference")

	token := parser.next()

	//? If the peek is a `.`, then this is an object property reference.
	ast := InitAST(AST_ObjectReference, context, parent, token.Line, token.Column)
	ref := ast.AsPropertyReference()
	ref.Object = lhs
	ref.Value = parser.parseIdentifierExpression(parent, context)
	ast.ResolvedType = ref.Value.ResolvedType
	return lhs
}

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

func (lmkParser *LmkParser) parseIdentifierUnit(parent *LmkAst, context *LmkAst, fnCall *LmkFunctionCall) *LmkAst {
	// We should have our identifier.
	token := lmkParser.next()
	peek := lmkParser.peek(1)

	// Create the AST.
	var ast *LmkAst = nil

	//? If this is a function call...
	switch peek.TokenType {
	case TokenLParen:
		//? If the peek is a `(` then this is a function call.
		if fnCall == nil {
			ast = InitAST(AST_FunctionCall, context, parent, token.Line, token.Column)
			fnCall = ast.AsFunctionCall()
			lmkParser.parseFunctionCall(parent, context, fnCall)
			ast.Id = fnCall.FunctionIdentifier.Uid
			ast.setAlias(context)
		} else {
			lmkParser.parseFunctionCall(parent, context, fnCall)
		}
	case TokenLBracket:
		//? If the peek is a `[`, then this has a template utilization. We would want
		//? to be smart about this because we would need to be able to judge somewhat if this is
		//? a function call or a type identifier.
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

func (lmkParser *LmkParser) parseIdentifier(parent *LmkAst, context *LmkAst, fnCall *LmkFunctionCall) *LmkAst {
	// We should have our identifier.
	token := lmkParser.next()
	peek := lmkParser.peek(1)

	// Create the AST.
	var ast *LmkAst = nil

	//? If this is a static reference...
	if peek.TokenType == TokenStaticReference {
		ast = InitAST(AST_StaticReference, context, parent, token.Line, token.Column)
		ref := ast.AsPropertyReference()
		previous := ref

		// Now, we begin to parse each one.
		for peek.TokenType == TokenStaticReference {
			object := lmkParser.parseIdentifierUnit(ast, context, fnCall)

			// Then build the next property reference here.
			prop := createPropertyReference(true)
			prop.Name = object.Id
			prop.Head = ref
			prop.Previous = previous
			prop.Value = object

			// If this is a function call, break because after that, it is no longer possibly
			// a static reference.
			if object.Type == AST_FunctionCall {
				ast.ResolvedType = AST_FunctionCall
				break
			}

			// Move forward.
			ast.ResolvedType = AST_Identifier
			peek = lmkParser.peek(1)
			previous.Next = prop
			previous = prop
		}
	} else if peek.TokenType == TokenDotClass {
		//? If the peek is a `.`, then this is an object property reference.
		ast = InitAST(AST_ObjectReference, context, parent, token.Line, token.Column)
		ref := ast.AsPropertyReference()
		previous := ref

		// Now, we begin to parse each one.
		for peek.TokenType == TokenStaticReference {
			object := lmkParser.parseIdentifierUnit(ast, context, fnCall)

			// Then build the next property reference here.
			prop := createPropertyReference(false)
			prop.Name = object.Id
			prop.Head = ref
			prop.Previous = previous
			prop.Value = object

			// Move forward.
			peek = lmkParser.peek(1)
			previous.Next = prop
			previous = prop
		}

		//? If this ended in a function call, then we need to set the resolved type.
		if previous.Value.Type == AST_FunctionCall {
			ast.ResolvedType = AST_FunctionCall
		} else {
			ast.ResolvedType = AST_Identifier
		}
	} else {
		//? Just an identifier
		ast = lmkParser.parseIdentifierUnit(parent, context, fnCall)
	}

	// Return this one.
	return ast
}

func (lmkParser *LmkParser) parseExpression(parent *LmkAst, context *LmkAst) *LmkAst {

	return nil
}

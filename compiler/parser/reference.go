package parser

func (lmkParser *LmkParser) parseStaticPropertyReference(parent *LmkAst, context *LmkAst) *LmkAst {
	token := lmkParser.next()
	peek := lmkParser.peek(1)

	ast := InitAST(AST_StaticReference, context, parent, token.Line, token.Column)
	ref := ast.AsPropertyReference()
	previous := ref

	// Now, we begin to parse each one.
	for peek.TokenType == TokenStaticReference {
		object := lmkParser.parseSingleIdentifier(ast, context)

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

	return ast
}

func (lmkParser *LmkParser) parsePropertyReference(parent *LmkAst, context *LmkAst) *LmkAst {
	token := lmkParser.next()
	peek := lmkParser.peek(1)

	//? If the peek is a `.`, then this is an object property reference.
	ast := InitAST(AST_ObjectReference, context, parent, token.Line, token.Column)
	ref := ast.AsPropertyReference()
	previous := ref

	// Now, we begin to parse each one.
	for peek.TokenType == TokenStaticReference {
		object := lmkParser.parseSingleIdentifier(ast, context)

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

	return ast
}

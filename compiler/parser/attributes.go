package parser

// Helper function used to parse a single attribute reference for an AST.
func (lmkParser *LmkParser) parseAttribute(context *LmkAst) *LmkAst {
	// Eat this.
	lmkParser.eat(TokenAnnotation, "the annotation token '#' to signify that this is an attribute utilization")

	// We should have our identifier.
	ast := lmkParser.parseFunctionCall(context, context)
	ast.Type = AST_Annotation
	ast.ResolvedType = AST_Annotation
	ast.setAlias(context)

	// Return this one.
	return ast
}

// Helper function used to parse the attribute references of an AST.
func (lmkParser *LmkParser) parseAttributeReferences(context *LmkAst) []*LmkAst {
	values := make([]*LmkAst, 0, 1)
	token := lmkParser.next()

	for token.TokenType == TokenAnnotation {
		values = append(values, lmkParser.parseAttribute(context))
		token = lmkParser.next()
	}

	return values
}

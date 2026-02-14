package parser

// Helper function used to parse a single attribute reference for an AST.
func (parser *LmkParser) parseAttribute(parent, context *LmkAst) *LmkAst {
	// Eat this.
	parser.eat(TokenAnnotation, "the annotation token '#' to signify that this is an attribute utilization")

	// We should have our identifier.
	ast := parser.parseFunctionCall(parent, context)
	ast.Type = AST_Annotation
	ast.ResolvedType = AST_Annotation
	ast.setAlias(context)

	// Return this one.
	return ast
}

// Helper function used to parse the attribute references of an AST.
func (parser *LmkParser) parseAttributeReferences(parent, context *LmkAst) []*LmkAst {
	values := make([]*LmkAst, 0, 1)
	token := parser.next()

	for token.TokenType == TokenAnnotation {
		values = append(values, parser.parseAttribute(parent, context))
		token = parser.next()
	}

	return values
}

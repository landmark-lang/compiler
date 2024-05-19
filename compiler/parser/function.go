package parser

func (lmkParser *LmkParser) parseFunctionDeclaration(parent *LmkAst, context *LmkAst, flags uint32, scope uint32) *LmkAst {
	// Eat this.
	lmkParser.eat(TokenFunction, "the \"fn\" token to signify the start of the declaration of a function")

	// We should have our identifier.
	token := lmkParser.eat(TokenIdentifier, "a valid identifier that denotes the name of the function that is being declared")

	// Create the AST.
	ast := InitAST(AST_FunctionDeclaration, parent, context, token.Line, token.Column)
	ast.Id = token.Value
	ast.setAlias(parent)

	// This is fine.

	// Bind the scope and flags...
	ast.Scope = scope
	ast.Flags = flags

	// Return this one.
	return ast
}

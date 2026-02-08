package parser

func (lmkParser *LmkParser) parseStaticPropertyReference(parent *LmkAst, context *LmkAst) *LmkAst {
	token := lmkParser.next()

	ast := InitAST(AST_StaticReference, context, parent, token.Line, token.Column)
	ref := ast.AsPropertyReference()
	ref.Value = lmkParser.parseIdentifierStatement(ast, context)

	return ast
}

func (lmkParser *LmkParser) parsePropertyReference(parent *LmkAst, context *LmkAst) *LmkAst {
	token := lmkParser.next()

	//? If the peek is a `.`, then this is an object property reference.
	ast := InitAST(AST_ObjectReference, context, parent, token.Line, token.Column)
	ref := ast.AsPropertyReference()
	ref.Value = lmkParser.parseIdentifierStatement(ast, context)

	return ast
}

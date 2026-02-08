package parser

func (lmkParser *LmkParser) parseStaticPropertyReference(parent *LmkAst, context *LmkAst) *LmkAst {
	token := lmkParser.eat(TokenIdentifier, "a valid identifier that denotes the name of the class that is being referenced")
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
	ref.Value = lmkParser.parseIdentifierStatement(ast, context)

	return ast
}

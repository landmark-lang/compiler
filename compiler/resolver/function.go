package resolver

import "lmc/compiler/parser"

func (resolver *LmkAstResolver) ResolveFunctionDeclaration(ast *parser.LmkAst) {
	fnData := ast.AsFunction()

	if fnData.ReturnType != nil {
		resolver.ResolveType(fnData.ReturnType)
	}

	for _, param := range fnData.Identifier.Args {
		resolver.ResolveVariableDeclaration(param)
	}
}

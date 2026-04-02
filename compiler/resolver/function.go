package resolver

import "lmc/compiler/parser"

func (resolver *LmkAstResolver) ResolveFunctionDeclaration(ast *parser.LmkAst) {
	// Initialize the context for this function.
	resolver.PushContext(ast)
	defer resolver.PopContext()

	fnData := ast.AsFunction()

	// If this has a generic template...
	if fnData.GenericTemplate != nil {
		resolver.ResolveGenericTemplate(fnData.GenericTemplate)
	}

	// Resolve the return type of this function.
	if fnData.ReturnType != nil {
		resolver.ResolveType(fnData.ReturnType)
	}

	// Resolve the parameters of this function.
	for _, param := range fnData.Identifier.Args {
		resolver.ResolveVariableDeclaration(param)
	}

	// Resolve the body of this function.
	if fnData.Children != nil {
		for _, item := range fnData.Children.Children {
			resolver.ResolveStatement(item)
		}
	}
}

func (resolver *LmkAstResolver) ResolveFunctionCall(ast *parser.LmkAst) {
	callData := ast.AsFunctionCall()
	if callData.Tagged != nil {
		resolver.ResolveExpression(callData.Tagged)
	}
	if callData.FunctionIdentifier != nil {
		for _, arg := range callData.FunctionIdentifier.Args {
			resolver.ResolveExpression(arg)
		}
	}
}

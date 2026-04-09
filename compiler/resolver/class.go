package resolver

import "lmc/compiler/parser"

func (resolver *LmkAstResolver) ResolveClass(ast *parser.LmkAst) {
	//? If this has been resolved, leave.
	if ast.Resolved {
		return
	}

	// Initialize the context for this class.
	context := resolver.PushContext(ast)
	defer resolver.PopContext()

	classData := ast.AsClass()
	alias := ast.Alias

	if classData.GenericTemplate != nil {
		alias = alias + classData.GenericTemplate.String()
	}

	if classData.Children == nil {
		return
	}

	for _, child := range classData.Children.Children {
		if child.DoesTypeMatch(parser.AST_FunctionDeclaration) {
			resolver.ResolveFunctionDeclaration(child)
			context.AddFunction(child)
		} else if child.DoesTypeMatch(parser.AST_VariableDeclaration) {
			resolver.ResolveVariableDeclaration(child)
			context.AddValue(child)
		}
	}

	//? Set the resolved flag to true to avoid re-resolving this class in the future.
	ast.Resolved = true
}

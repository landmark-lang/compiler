package resolver

import "lmc/compiler/parser"

func (resolver *LmkAstResolver) ResolveClass(ast *parser.LmkAst) {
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
		if child.DoesTypeMatch(parser.AST_VariableDeclaration) {
			resolver.ResolveVariableDeclaration(child)
			context.Values.AsNamespace().Children.AddChild(child)
		} else if child.DoesTypeMatch(parser.AST_FunctionDeclaration) {
			resolver.ResolveFunctionDeclaration(child)
			context.Functions.AsNamespace().Children.AddChild(child)
		}
	}
}

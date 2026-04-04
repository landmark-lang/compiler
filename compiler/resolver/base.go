package resolver

import (
	"lmc/compiler/parser"
)

func (resolver *LmkAstResolver) ResolveBase(ast *parser.LmkAst) {
	// Initialize the context for this base.
	context := resolver.PushContext(ast)
	defer resolver.PopContext()

	baseData := ast.AsBase()
	alias := ast.Alias

	if baseData.GenericTemplate != nil {
		alias = alias + baseData.GenericTemplate.String()
	}

	if baseData.Children == nil {
		return
	}

	for _, child := range baseData.Children.Children {
		if child.DoesTypeMatch(parser.AST_VariableDeclaration) {
			resolver.ResolveVariableDeclaration(child)
			context.AddValue(child)
		} else if child.DoesTypeMatch(parser.AST_FunctionDeclaration) {
			resolver.ResolveFunctionDeclaration(child)
			context.AddFunction(child)
		}
	}
}

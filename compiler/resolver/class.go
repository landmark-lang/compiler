package resolver

import "lmc/compiler/parser"

func (resolver *LmkAstResolver) ResolveClass(ast *parser.LmkAst) {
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
		} else if child.DoesTypeMatch(parser.AST_FunctionDeclaration) {
			resolver.ResolveFunctionDeclaration(child)
		}
	}
}

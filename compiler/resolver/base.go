package resolver

import (
	"fmt"
	"lmc/compiler/parser"
)

func (resolver *LmkAstResolver) ResolveBase(ast *parser.LmkAst) {
	baseData := ast.AsBase()
	alias := ast.Alias

	if baseData.GenericTemplate != nil {
		alias = alias + baseData.GenericTemplate.String()
	}

	if baseData.Children == nil {
		return
	}

	for _, child := range baseData.Children.Children {
		fmt.Printf("(%s) BASE CHILD --> %s\n", resolver.CurrentNamespace.Source, child.Alias)
		if child.DoesTypeMatch(parser.AST_VariableDeclaration) {
			resolver.ResolveVariableDeclaration(child)
		} else if child.DoesTypeMatch(parser.AST_FunctionDeclaration) {
			resolver.ResolveFunctionDeclaration(child)
		}
	}
}

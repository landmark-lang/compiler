package resolver

import "lmc/compiler/parser"

func (resolver *LmkAstResolver) ResolveVariableDeclaration(ast *parser.LmkAst) {
	varData := ast.AsVariable()

	if varData.DataType != nil {
		resolver.ResolveType(varData.DataType)
	}

	if varData.InitialValue != nil {
		if varData.InitialValue.Type == parser.AST_Namespace {
			resolver.ResolveNamespace(varData.InitialValue)
		} else {
			resolver.ResolveExpression(varData.InitialValue)
		}
	}
}

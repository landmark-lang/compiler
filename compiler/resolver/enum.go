package resolver

import (
	"lmc/compiler/parser"
)

func (resolver *LmkAstResolver) ResolveEnumVariant(ast *parser.LmkAst) {
	variant := ast.AsEnumVariant()
	if variant.DataType != nil {
		resolver.ResolveType(variant.DataType)
	}
	for _, param := range variant.Parameters {
		resolver.ResolveType(param)
	}
}

func (resolver *LmkAstResolver) ResolveEnum(ast *parser.LmkAst) {
	if ast.Resolved {
		return
	}

	resolver.PushContext(ast)
	defer resolver.PopContext()

	enumData := ast.AsEnum()
	if enumData.Children == nil {
		return
	}

	for _, child := range enumData.Children.Children {
		if child.DoesTypeMatch(parser.AST_EnumVariant) {
			resolver.ResolveEnumVariant(child)
		} else if child.DoesTypeMatch(parser.AST_VariableDeclaration) {
			resolver.ResolveVariableDeclaration(child)
		} else if child.DoesTypeMatch(parser.AST_FunctionDeclaration) {
			resolver.ResolveFunctionDeclaration(child)
		}
	}

	ast.Resolved = true
}

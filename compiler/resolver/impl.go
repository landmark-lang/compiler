package resolver

import "lmc/compiler/parser"

func NewResolver(parser *parser.LmkParser) *LmkAstResolver {
	resolver := &LmkAstResolver{
		TypeMetadataMap: make(map[uint64]*LmkTypeMetadata),
		TypeAliasMap:    make(map[string]*LmkTypeMetadata),
	}

	return resolver
}

func (resolver *LmkAstResolver) ResolveNamespace(ast *parser.LmkAst) {
	oldNamespace := resolver.CurrentNamespace
	resolver.CurrentNamespace = ast
	namespace := ast.AsNamespace()

	for _, imported := range namespace.Imports {
		resolver.ResolveNamespace(imported)
	}

	for _, item := range namespace.Children.Children {
		switch item.Type {
		case parser.AST_BaseDeclaration:
			{
				resolver.ResolveBase(item)
			}
		case parser.AST_ClassDeclaration:
			{
				resolver.ResolveClass(item)
			}
		case parser.AST_FunctionDeclaration:
			{
				resolver.ResolveFunctionDeclaration(item)
			}
		case parser.AST_VariableDeclaration:
			{
				resolver.ResolveVariableDeclaration(item)
			}
		}
	}

	resolver.CurrentNamespace = oldNamespace
}

func (resolver *LmkAstResolver) GetTypeByAlias(alias string) *LmkTypeMetadata {
	resolvedType := resolver.TypeAliasMap[alias]
	return resolvedType
}

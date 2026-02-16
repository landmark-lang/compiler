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
	namespace := ast.AsNamespace()

	for _, item := range namespace.Children.Children {
		switch item.Type {
		case parser.AST_BaseDeclaration:
			{
				resolver.ResolveBase(item)
			}
		}
	}
}

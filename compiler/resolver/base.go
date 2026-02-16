package resolver

import "lmc/compiler/parser"

func (resolver *LmkAstResolver) ResolveBase(ast *parser.LmkAst) {
	baseData := ast.AsBase()

	if baseData.GenericTemplate != nil {
	}
}

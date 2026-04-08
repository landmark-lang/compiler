package resolver

import (
	"fmt"
	"lmc/compiler/parser"
	"lmc/config"
)

// SubstituteTypeTemplate performs generic substitutions on an AST node.
func (resolver *LmkAstResolver) SubstituteTypeTemplate(ast *parser.LmkAst, template *parser.LmkGenericTemplate) *parser.LmkAst {
	if template == nil {
		config.PrintError("Cannot substitute type template: template is nil")
		return ast
	}

	if template == ast.GetGenericTemplate() {
		config.PrintWarning("Found stub generics implementation")
		return ast
	}

	config.PrintWarning(fmt.Sprintf("Substituting type template for AST node: %p vs %p", template, ast.GetGenericTemplate()))

	return ast
}

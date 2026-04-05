package resolver

import (
	"lmc/compiler/parser"
)

// SubstituteTypeTemplate performs generic substitutions on an AST node.
// Currently, this is a stub as per the instructions.
// TODO: Implement generic substitutions reliably by cloning the AST and replacing template types.
// For reference, see lmk_parser_substituteTypeTemplate in the original C compiler (template.c).
func (resolver *LmkAstResolver) SubstituteTypeTemplate(ast *parser.LmkAst, template *parser.LmkAst) *parser.LmkAst {
	// If we cannot complete generic substitutions reliably, please just leave the code as a stub with a TODO: comment.
	return ast
}

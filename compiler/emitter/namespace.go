package emitter

import (
	"fmt"
	"lmc/compiler/parser"
	"lmc/config"
)

func (emitter *LmkEmitter) EmitNamespace(ast *parser.LmkAst) *LmkEmissionData {
	data := newEmissionData()
	namespace := ast.AsNamespace()

	// We need to emit the contents of the namespace before we can emit the namespace itself because
	// we need to know what types and functions are defined in the namespace to emit the
	// namespace correctly. This is because we need to know what types and functions are defined in
	// the namespace to determine where to put the emitted code for those types and functions.
	for _, item := range namespace.Children.Children {
		switch item.Type {
		case parser.AST_BaseDeclaration:
			{
				emitter.EmitBase(item, data)
			}
		default:
			config.PrintError(fmt.Sprintf("Unknown namespace child type %d", item.ResolvedType))
		}
	}

	return data
}

func (emitter *LmkEmitter) EmitBase(ast *parser.LmkAst, data *LmkEmissionData) {

}

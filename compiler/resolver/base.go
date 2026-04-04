package resolver

import (
	"fmt"
	"lmc/compiler/parser"
	"lmc/config"
)

func (resolver *LmkAstResolver) ResolveBase(ast *parser.LmkAst) {
	// Initialize the context for this base.
	context := resolver.PushContext(ast)
	defer resolver.PopContext()

	baseData := ast.AsBase()
	alias := ast.Alias

	if baseData.GenericTemplate != nil {
		alias = alias + baseData.GenericTemplate.String()
	}

	if baseData.Children == nil {
		return
	}

	for _, child := range baseData.Children.Children {
		if child.DoesTypeMatch(parser.AST_VariableDeclaration) {
			resolver.ResolveVariableDeclaration(child)
			context.AddValue(child)
		} else if child.DoesTypeMatch(parser.AST_FunctionDeclaration) {
			resolver.ResolveFunctionDeclaration(child)
			context.AddFunction(child)
		}
	}
}

func (resolver *LmkAstResolver) ResolveBaseImplementation(ast *parser.LmkAst) {
	baseImplData := ast.AsBaseImplementation()

	if baseImplData.Computed {
		return
	}

	if baseImplData.Base == nil || baseImplData.Class == nil {
		config.PrintCompilerError(ast.Source, fmt.Sprintf("Base implementation does not have a base type or implementation class"), int(ast.Line), int(ast.Column))
		return
	}

	resolver.ResolveType(baseImplData.Base)
	resolver.ResolveType(baseImplData.Class)

	resolvedClassData := baseImplData.Class.TypeData
	resolvedBaseData := baseImplData.Base.TypeData

	if resolvedClassData == nil {
		config.PrintCompilerError(ast.Source, fmt.Sprintf("Base implementation does not have a valid implementation class"), int(ast.Line), int(ast.Column))
		return
	}

	if resolvedBaseData == nil {
		config.PrintCompilerError(ast.Source, fmt.Sprintf("Base implementation does not have a valid base type"), int(ast.Line), int(ast.Column))
		return
	}

	resolvedClass := resolvedClassData.AsClass()

	for _, child := range baseImplData.Children.Children {
		if child.DoesTypeMatch(parser.AST_VariableDeclaration) {
			resolver.ResolveVariableDeclaration(child)
		} else if child.DoesTypeMatch(parser.AST_FunctionDeclaration) {
			resolver.ResolveFunctionDeclaration(child)
		}

		resolvedClass.Children.AddChild(child)
	}

	baseImplData.Computed = true
}

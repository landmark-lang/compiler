package resolver

import (
	"fmt"
	"lmc/compiler/parser"
	"lmc/config"
)

func (resolver *LmkAstResolver) Preprocess() {
	for _, ns := range resolver.Parser.Namespaces {
		resolver.CurrentNamespace = ns
		resolver.preprocessNamespace(ns)
	}
}

func (resolver *LmkAstResolver) preprocessNamespace(ast *parser.LmkAst) {
	if ast.Type != parser.AST_Namespace {
		return
	}

	// Push context for the namespace
	resolver.PushContext(ast)
	defer resolver.PopContext()

	ns := ast.AsNamespace()

	if ns.Preprocessed {
		return
	}

	if ns.Children != nil {
		for _, child := range ns.Children.Children {
			if child.Type == parser.AST_BaseImplementation {
				resolver.ResolveBaseImplementation(child)
			} else if child.Type == parser.AST_Namespace {
				resolver.preprocessNamespace(child)
			} else if child.Type == parser.AST_VariableDeclaration && child.AsVariable().InitialValue.IsOfType(parser.AST_Namespace) {
				resolver.ResolveNamespace(child.AsVariable().InitialValue)
			}
		}
	}

	if ns.Imports != nil {
		for _, imp := range ns.Imports {
			resolver.preprocessNamespace(imp)
		}
	}

	ns.Preprocessed = true
}

func (resolver *LmkAstResolver) ResolveBaseImplementation(ast *parser.LmkAst) {
	if ast.Resolved {
		return
	}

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

	if resolvedBaseData.AsBase().GenericTemplate != nil && baseImplData.Base.Template == nil {
		config.PrintDebug("Base implementation '%s' for '%s' does not have a generic template, but the base type does", resolvedBaseData.Alias, resolvedClassData.Alias)
		baseImplData.Base.Template = resolvedBaseData.AsBase().GenericTemplate
	}

	if resolvedClassData.AsClass().GenericTemplate != nil && baseImplData.Class.Template == nil {
		config.PrintDebug("Base implementation '%s' for '%s' does not have a generic template, but the class does", resolvedBaseData.Alias, resolvedClassData.Alias)
		baseImplData.Class.Template = resolvedClassData.AsClass().GenericTemplate
	}

	resolvedClass := resolvedClassData.AsClass()
	children := baseImplData.Children

	//? This is now computed
	baseImplData.Computed = true

	//? This is fine too.
	if children == nil {
		return
	}

	//? This is the base we are currently implementing in scope.
	oldBase := resolvedClass.ImplementedBase
	resolvedClass.ImplementedBase = resolvedBaseData
	resolvedClass.AddImplementedBase(resolvedBaseData)

	//? Now, resolve the children.
	for _, child := range children.Children {
		// Before resolving, we might need to substitute generics in the child.

		if child.DoesTypeMatch(parser.AST_VariableDeclaration) {
			resolver.ResolveVariableDeclaration(child)
		} else if child.DoesTypeMatch(parser.AST_FunctionDeclaration) {
			resolver.ResolveFunctionDeclaration(child)
		}

		if resolvedClass.Children == nil {
			resolvedClass.Children = new(parser.LmkBlock)
			resolvedClass.Children.Children = make([]*parser.LmkAst, 0, 4)
		}

		resolvedClass.Children.AddChild(child)
	}

	resolvedClass.ImplementedBase = oldBase
	ast.Resolved = true
}

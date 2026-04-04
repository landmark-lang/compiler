package resolver

import (
	"lmc/compiler/parser"
)

func (resolver *LmkAstResolver) ResolveStatement(ast *parser.LmkAst) {
	switch ast.Type {
	case parser.AST_If, parser.AST_When, parser.AST_While:
		conditional := ast.AsConditional()
		if conditional.Condition != nil {
			resolver.ResolveExpression(conditional.Condition)
		}

		if conditional.Children != nil {
			for _, child := range conditional.Children.Children {
				resolver.ResolveStatement(child)
			}
		}

		if conditional.Branch != nil {
			resolver.ResolveStatement(conditional.Branch)
		}

	case parser.AST_Else, parser.AST_Forever:
		block := ast.AsBlock()
		if block != nil {
			for _, child := range block.Children {
				resolver.ResolveStatement(child)
			}
		}

	case parser.AST_VariableDeclaration:
		resolver.ResolveVariableDeclaration(ast)

	case parser.AST_Directive:
		directive := ast.AsDirective()
		if directive.Type == parser.ASTDirective_Return {
			resolver.ResolveReturn(ast)
		}

	default:
		resolver.ResolveExpression(ast)
	}
}

func (resolver *LmkAstResolver) ResolveReturn(ast *parser.LmkAst) {
	directive := ast.AsDirective()
	if directive.Arg1 != nil {
		resolver.ResolveExpression(directive.Arg1)
	}
}

func (resolver *LmkAstResolver) ResolveVariableDeclaration(ast *parser.LmkAst) {
	varData := ast.AsVariable()

	if varData.DataType != nil {
		resolver.ResolveType(varData.DataType)
	}

	if varData.InitialValue != nil {
		//? If this is a namespace that we are assigning to this variable.
		if varData.InitialValue.Type == parser.AST_Namespace {
			resolver.ResolveNamespace(varData.InitialValue)
		} else if varData.InitialValue.Type == parser.AST_FunctionDeclaration {
			//? If this is an anonymous function...
			resolver.ResolveValueFunction(varData.InitialValue)
		} else {
			//? Otherwise... we just optimize this expression as it is.
			resolver.ResolveExpression(varData.InitialValue)
		}

		// If the data type of this variable is not yet defined... then we need to fetch it from the initial value.
		if varData.DataType == nil {
			varData.DataType = resolver.GetDataType(varData.InitialValue)
		} else {
			//? If both types are defined, and they do not match.
			rhsType := resolver.GetDataType(varData.InitialValue)
			if rhsType != nil && varData.DataType.Typename != rhsType.Typename {
				resolver.ReportInvalidAssignment(ast, varData.DataType, rhsType)
			}
		}
	}
}

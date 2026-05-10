package resolver

import (
	"fmt"
	"lmc/compiler/parser"
	"lmc/config"
)

func (resolver *LmkAstResolver) IsTemplateSatisfiedBy(generics, substitute *parser.LmkGenericTemplate) error {
	sourceTypes := generics.GetList()
	substituteTypes := substitute.GetList()

	if len(sourceTypes) != len(substituteTypes) {
		return fmt.Errorf("source and substitute types have different lengths")
	}

	for i, substituteType := range substituteTypes {
		sourceType := sourceTypes[i]

		if substituteType.Typename == sourceType.Typename || substituteType.Typename == "?" || sourceType.ValueType != parser.ValueType_Template {
			continue
		}

		genericData := sourceType.TypeData.AsGenericType()
		constraint := genericData.Constraint

		if constraint == nil {
			continue
		}

		//? Resolve the constraint first and foremost.
		resolver.ResolveType(sourceType)
		resolver.ResolveType(substituteType)
		resolver.ResolveType(constraint)

		//? After resolving the constraint, we then check to see if this is good and fine.
		isDependent := false

		//? Okay then.
		if constraint.TypeData.ResolvedType == parser.AST_ClassDeclaration {
			isDependent = substituteType.Typename == constraint.Typename
		} else if substituteType.ValueType != parser.ValueType_Concrete {
			return fmt.Errorf("substitute type is not concrete")
		} else if substituteType.TypeData.ResolvedType == parser.AST_ClassDeclaration {
			isDependent = substituteType.TypeData.AsClass().HasDependency(constraint.Typename)
		} else if substituteType.TypeData.ResolvedType == parser.AST_BaseDeclaration {
			// TODO: See of this stands the test of time.
			isDependent = substituteType.TypeData.Alias == constraint.TypeData.Alias
		}

		//? Now, if this constraint is disallowed...
		if genericData.Disallow && isDependent {
			return fmt.Errorf("constraint is disallowed")
		}

		//? If it is, however, allowed...
		if !genericData.Disallow && !isDependent {
			return fmt.Errorf("constraint is allowed but not satisfied")
		}
	}

	return nil
}

// SubstituteTypeTemplate performs generic substitutions on an AST node.
func (resolver *LmkAstResolver) SubstituteTypeTemplate(ast *parser.LmkAst, template *parser.LmkGenericTemplate, dataType *parser.LmkDataType) *parser.LmkAst {
	currentCtx := resolver.CurrentContext()

	if currentCtx == nil {
		config.PrintError("Cannot substitute type template: no current context")
		return ast
	}

	if template == nil {
		config.PrintError("Cannot substitute type template: template is nil")
		return ast
	}

	if ast == nil {
		config.PrintError("Cannot substitute type template: AST is nil")
		return ast
	}

	originalTemplate := ast.GetGenericTemplate()
	substitutedTemplate := template

	if originalTemplate == substitutedTemplate {
		config.PrintDebug("Found stub generics implementation")
		return ast
	}

	//? Now, let us check if this template is satisfied by the other one.
	if err := resolver.IsTemplateSatisfiedBy(originalTemplate, substitutedTemplate); err != nil {
		config.PrintCompilerError(currentCtx.Ast.Source, fmt.Sprintf("Failed to substitute type template: %s", err.Error()), dataType.Line, dataType.Column)
		return ast
	}

	//? If it is satisfied, we can perform the substitution.
	return ast
}

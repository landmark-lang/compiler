package parser

import (
	"fmt"
	"lmc/config"
	"strings"
)

func (generics *LmkGenericTemplate) String() string {
	if len(generics.list) == 0 {
		return ""
	}

	if generics.value == "" {
		var sb strings.Builder
		sb.WriteString("[")
		for i, entry := range generics.list {
			sb.WriteString(entry.Typename)
			if i != len(generics.list)-1 {
				sb.WriteString(", ")
			}
		}

		sb.WriteString("]")
		generics.value = sb.String()
	}

	return generics.value
}

func (generic *LmkGenericType) String() string {
	var sb strings.Builder
	if generic.Constraint != nil {
		if generic.Disallow {
			sb.WriteString(" ! ")
		} else {
			sb.WriteString(" = ")
		}
		sb.WriteString(generic.Constraint.Typename)
	}
	return sb.String()
}

func (generics *LmkGenericTemplate) GetList() []*LmkDataType {
	return generics.list
}

func (generics *LmkGenericTemplate) GetUnsatisfiedEntries() uint32 {
	return generics.unsatisfiedEntries
}

func (generics *LmkGenericTemplate) GetImplementations() []*LmkAst {
	return generics.implementations
}

func (generics *LmkGenericTemplate) AddImplementation(implementation *LmkAst) {
	generics.implementations = append(generics.implementations, implementation)
}

func (generics *LmkGenericTemplate) IsSatisfied() bool {
	return !generics.IsUnsatisfied()
}

func (generics *LmkGenericTemplate) IsUnsatisfied() bool {
	return generics.unsatisfiedEntries > 0
}

func (generics *LmkGenericTemplate) IsDeclaration() bool {
	return generics.unsatisfiedEntries == uint32(len(generics.list))
}

func (generics *LmkGenericTemplate) IsPartiallySatisfied() bool {
	return generics.unsatisfiedEntries < uint32(len(generics.list)) && generics.unsatisfiedEntries > 0
}

func (parser *LmkParser) parseGenerics(parent *LmkAst, context *LmkAst) *LmkGenericTemplate {
	// This is our raw template LmkAst
	parser.eat(TokenLBracket, "the '[' token to start the argument list for this generics template")

	// The value of the template as a literal.
	var rawValue strings.Builder
	rawValue.WriteString("[")

	// This is fine first.
	value := new(LmkGenericTemplate)
	value.unsatisfiedEntries = 0
	value.list = nil
	value.implementations = []*LmkAst{}

	// Get the next token.
	token := parser.next()

	//? While this is not the end of the template...
	for token.TokenType != TokenRBracket {
		token = parser.next()

		var typeData *LmkDataType = nil

		//? If this is a generic type identifier, then we need to add this to the list of unsatisfied entries for this template.
		switch token.TokenType {
		case TokenTypeDeclaration:
			parser.eat(TokenTypeDeclaration, "the `type` keyword to start the declaration of this current template parameter")
			token = parser.eat(TokenIdentifier, "an identifier for this generic type in the template")

			// This is fine.
			typeAST := InitAST(AST_GenericType, context, parent, token.Line, token.Column)
			typeAST.Id = token.Value
			typeAST.Alias = fmt.Sprintf("%s_$$%s", parent.Alias, token.Value)

			// Then we get the generic type.
			generics := typeAST.AsGenericType()

			// Properly add this to the template
			value.unsatisfiedEntries += 1
			rawValue.WriteString(typeAST.Alias)

			// Look forward in the token tree.
			token = parser.next()

			// Move forward with parsing the other aspects.
			if token.TokenType == TokenLogicalNot || token.TokenType == TokenLogicalEquals {
				// Move forward intelligently
				parser.eat(token.TokenType, "?????")
				generics.Disallow = token.TokenType == TokenLogicalNot

				// This is fine.
				token = parser.next()

				//? While this is not yet at the end of this list.
				restrictedType := parser.parseTypeIdentifier(parent, context)

				// If this is fine.
				if restrictedType != nil {
					generics.Constraint = restrictedType
				}

				// Eat the right parenthesis and move forward from there
				token = parser.next()
			}

			typeData = initDataType(typeAST.Id, int(token.Line), int(token.Column))
			typeData.IsReferenceType = false
			typeData.Template = nil
			typeData.TypeData = typeAST
			typeData.ValueType = ValueType_Template
			typeData.Typename = typeAST.Alias
		case TokenGenericWildcard:
			genWild := parser.eat(TokenGenericWildcard, "the '?' token to denote an unsatisfied generic type in this template")
			typeData = initDataType("?", int(genWild.Line), int(genWild.Column))
			typeData.IsReferenceType = false
			typeData.Template = nil
			typeData.TypeData = nil
			typeData.ValueType = ValueType_Template
			typeData.Typename = "?"
			value.unsatisfiedEntries += 1
			rawValue.WriteString("?")
			token = parser.next()
		default:
			//? Otherwise, this is a concrete type that we need to parse.
			typeData = parser.parseTypeIdentifier(parent, context)
			rawValue.WriteString(typeData.Typename)
			token = parser.next()
		}

		// Add this to the template as a child
		value.list = append(value.list, typeData)

		//? Then it should be a comma
		if token.TokenType != TokenRBracket {
			parser.eat(TokenComma, "a comma ',' to separate the list of arguments for a generic template")
			rawValue.WriteString(", ")
			token = parser.next()
		}
	}

	//? If this has no members...
	if len(value.list) == 0 {
		config.PrintCompilerError(parser.File, "A generic template must have at least one parameter", int(token.Line), int(token.Column))
	}

	// Parse the end.
	parser.eat(TokenRBracket, "the ']' token to close this list of template parameters")

	// Finish this up.
	rawValue.WriteString("]")
	value.value = rawValue.String()

	// Return the compiled template at the end.
	return value
}

func (generics *LmkGenericTemplate) IsSatisfiedBy(substitute *LmkGenericTemplate) bool {
	_ = substitute
	panic("Not implemented yet")
}

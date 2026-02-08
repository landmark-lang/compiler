package parser

import (
	"lmc/config"
	"strings"
)

func (generics *LmkGenericTemplate) String() string {
	if len(generics.List) == 0 {
		return ""
	}

	if generics.value == "" {
		var sb strings.Builder
		sb.WriteString("[")
		for i, entry := range generics.List {
			sb.WriteString(entry.Typename)
			if i != len(generics.List)-1 {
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

func (generics *LmkGenericTemplate) IsSatisfiedBy(substitute *LmkGenericTemplate) bool {
	panic("Not implemented yet")

}

func (generics *LmkGenericTemplate) IsUnsatisfied() bool {
	return generics.UnsatisfiedEntries > 0
}

func (generics *LmkGenericTemplate) IsDeclaration() bool {
	return generics.UnsatisfiedEntries == uint32(len(generics.List))
}

func (lmkParser *LmkParser) parseGenerics(parent *LmkAst, context *LmkAst) *LmkGenericTemplate {
	// This is our raw templateLmkAst
	lmkParser.eat(TokenLBracket, "the '[' token to start the argument list for this generics template")

	// The value of the template as a literal.
	var rawValue strings.Builder
	rawValue.WriteString("[")

	// This is fine first.
	value := new(LmkGenericTemplate)
	value.UnsatisfiedEntries = 0
	value.List = nil

	// Get the next token.
	token := lmkParser.next()

	//? While this is not the end of the template...
	for token.TokenType != TokenRBracket {
		token = lmkParser.next()

		var typeData *LmkDataType = nil

		//? If this is a generic type identifier, then we need to add this to the list of unsatisfied entries for this template.
		switch token.TokenType {
		case TokenTypeDeclaration:
			lmkParser.eat(TokenTypeDeclaration, "the `type` keyword to start the declaration of this current template parameter")
			token = lmkParser.eat(TokenIdentifier, "an identifier for this generic type in the template")

			// This is fine.
			typeAST := InitAST(AST_GenericType, context, parent, token.Line, token.Column)
			typeAST.Id = token.Value
			typeAST.Alias = "$$"
			typeAST.Alias += token.Value

			// Then we get the generic type.
			generics := typeAST.AsGenericType()

			// Properly add this to the template
			value.UnsatisfiedEntries += 1
			rawValue.WriteString(typeAST.Alias)

			// Look forward in the token tree.
			token = lmkParser.next()

			// Move forward with parsing the other aspects.
			if token.TokenType == TokenLogicalNot || token.TokenType == TokenLogicalEquals {
				// Move forward intelligently
				lmkParser.eat(token.TokenType, "?????")
				generics.Disallow = token.TokenType == TokenLogicalNot

				// This is fine.
				token = lmkParser.next()

				//? While this is not yet at the end of this list.
				restrictedType := lmkParser.parseTypeIdentifier(parent, context)

				// If this is fine.
				if restrictedType != nil {
					generics.Constraint = restrictedType
				}

				// Eat the right parenthesis and move forward from there
				token = lmkParser.next()
			}

			typeData = initDataType(typeAST.Id)
			typeData.IsReferenceType = false
			typeData.Template = nil
			typeData.TypeData = typeAST
			typeData.ValueType = ValueType_Template
			typeData.Typename = typeAST.Alias
		case TokenGenericWildcard:
			lmkParser.eat(TokenGenericWildcard, "the '?' token to denote an unsatisfied generic type in this template")
			typeData = initDataType("?")
			typeData.IsReferenceType = false
			typeData.Template = nil
			typeData.TypeData = nil
			typeData.ValueType = ValueType_Template
			typeData.Typename = "?"
			value.UnsatisfiedEntries += 1
			rawValue.WriteString("?")
			token = lmkParser.next()
		default:
			//? Otherwise, this is a concrete type that we need to parse.
			typeData = lmkParser.parseTypeIdentifier(parent, context)
			rawValue.WriteString(typeData.Typename)
			token = lmkParser.next()
		}

		// Add this to the template as a child
		value.List = append(value.List, typeData)

		//? Then it should be a comma
		if token.TokenType != TokenRBracket {
			lmkParser.eat(TokenComma, "a comma ',' to separate the list of arguments for a generic template")
			rawValue.WriteString(", ")
			token = lmkParser.next()
		}
	}

	//? If this has no members...
	if len(value.List) == 0 {
		config.PrintCompilerError(lmkParser.File, "A generic template must have at least one parameter", int(token.Line), int(token.Column))
	}

	// Parse the end.
	lmkParser.eat(TokenRBracket, "the ']' token to close this list of template parameters")

	// Finish this up.
	rawValue.WriteString("]")
	value.value = rawValue.String()

	// Return the compiled template at the end.
	return value
}

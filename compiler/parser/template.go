package parser

import "strings"

func (lmkParser *LmkParser) parseTemplateDeclaration(parent *LmkAst, context *LmkAst) *LmkGenericTemplate {
	// This is our raw templateLmkAst
	lmkParser.eat(TokenLBracket, "the '[' token to start the argument list for this generics declaration")

	// The value of the template as a literal.
	var rawValue strings.Builder
	rawValue.WriteString("[")

	// This is fine first.
	value := new(LmkGenericTemplate)
	value.IsDeclaration = true
	value.UnsatisfiedEntries = 0
	value.List = nil

	// Get the next token.
	token := lmkParser.next()

	//? While this is not the end of the template...
	for token.TokenType != TokenRBracket {
		lmkParser.eat(TokenTypeDeclaration, "the `type` keyword to start the declaration of this current template parameter")
		token = lmkParser.eat(TokenIdentifier, "an identifier for this generic type in the template")

		// This is fine.
		typeID := InitAST(AST_GenericType, context, parent, token.Line, token.Column)
		typeID.Id = token.Value
		typeID.Alias = "$$"
		typeID.Alias += token.Value

		// Then we get the generic type.
		generics := typeID.AsGenericType()

		// Properly add this to the template
		value.UnsatisfiedEntries += 1
		rawValue.WriteString(typeID.Alias)

		// Look forward in the token tree.
		token = lmkParser.next()

		// Move forward with parsing the other aspects.
		if token.TokenType == TokenLogicalNot || token.TokenType == TokenLogicalEquals {
			// Move forward intelligently
			lmkParser.eat(token.TokenType, "?????")
			lmkParser.eat(TokenLParen, "left parenthesis '(' to indicate the beginning of the list of valid types for a generic type substitution constraints")

			// This is fine.
			token = lmkParser.next()

			//? While this is not yet at the end of this list.
			for token.TokenType != TokenRParen {
				result := lmkParser.parseTypeIdentifier()
				generics.Disallow = token.TokenType == TokenLogicalNot

				// If this is fine.
				if result != nil {
					generics.Constraints = append(generics.Constraints, result)
				}

				// Look forward.
				token = lmkParser.next()

				//? When you find a comma...
				if token.TokenType != TokenRParen {
					lmkParser.eat(TokenComma, "a comma ',' to separate the list of parameters in a generic substitution constraint.")
					token = lmkParser.next()
				}
			}

			// Eat the right parenthesis and move forward from there
			lmkParser.eat(TokenRParen, "failed to eat the right parenthesis")
			token = lmkParser.next()
		}

		// Add this to the template as a child
		value.List = append(value.List, typeID)

		//? Then it should be a comma
		if token.TokenType != TokenRBracket {
			lmkParser.eat(TokenComma, "a comma ',' to separate the list of arguments for a generic template")
			rawValue.WriteString(", ")
			token = lmkParser.next()
		}
	}

	// Parse the end.
	lmkParser.eat(TokenRBracket, "the ']' token to close this list of template parameters")

	// Finish this up.
	rawValue.WriteString("]")
	value.Value = rawValue.String()

	// Return the compiled template at the end.
	return value
}

func (lmkParser *LmkParser) parseTemplateUtilization(parent *LmkAst, context *LmkAst) *LmkGenericTemplate {
	// This is our raw templateLmkAst
	lmkParser.eat(TokenLesser, "the '<' token to start the argument list for this template declaration")

	// The value of the template as a literal.
	rawValue := "<"

	// This is fine first.
	value := new(LmkGenericTemplate)
	value.IsDeclaration = false
	value.UnsatisfiedEntries = 0
	value.List = nil

	// Get the next token.
	token := lmkParser.next()

	//? While this is not the end of the template...
	for token.TokenType != TokenGreater {
		token = lmkParser.eat(TokenIdentifier, "an identifier for this generic type in the template")

		// This is fine.
		typeID := InitAST(AST_GenericType, context, parent, token.Line, token.Column)
		typeID.Id = token.Value
		typeID.Alias = "$$"
		typeID.Alias += token.Value

		// Properly add this to the template
		value.UnsatisfiedEntries += 1
		rawValue += typeID.Alias

		// Add this to the template as a child
		value.List = append(value.List, typeID)

		//? Then it should be a comma
		if token.TokenType != TokenGreater {
			lmkParser.eat(TokenComma, "a comma ',' to separate the list of arguments for a generic template")
			rawValue += ", "
			token = lmkParser.next()
		}
	}

	// Parse the end.
	lmkParser.eat(TokenGreater, "the '>' token to close this list of template parameters")

	// Finish this up.
	rawValue += ">"
	value.Value = rawValue

	// This is fine.
	return value
}

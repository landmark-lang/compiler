package parser

import (
	"fmt"
	"lmc/config"
)

// Helper function used to parse the implementation of a base on a class in order to implement its structure.
func (parser *LmkParser) parseEnumDeclaration(context *LmkAst, flags uint32, scope uint32) *LmkAst {
	parser.eat(TokenEnum, "the \"enum\" token to signify the start of the declaration of an enum")
	token := parser.eat(TokenIdentifier, "a valid identifier that denotes the name of this enum that is being declared")

	// Initialize the data
	ast := InitAST(AST_EnumDeclaration, context, context, token.Line, token.Column)
	enum := ast.AsEnum()

	// Describe the AST.
	ast.Flags = ast.Flags | flags
	ast.Scope = scope
	ast.Id = token.Value
	ast.setAlias(context)

	// If this is some special identifier....
	if !IsLegalIdentifier(token.Value) {
		if context.Alias != ast.GetExpectedLocation() {
			config.PrintCompilerError(parser.File, fmt.Sprintf("Illegal identifier. The identifier '%s' is reserved for use in '%s' but found '%s'. This distribution of the Landmark development environment does not follow the required standards.", token.Value, ast.GetExpectedLocation(), context.Alias), int(token.Line), int(token.Column))
		}

		// This class is now a native class.
		ast.Flags |= ASTFlag_Native
	}

	//? Move forward...
	token = parser.next()

	//? If the next value is a left bracket, then this is an enum with a generic template.
	if token.TokenType == TokenLBracket {
		enum.GenericTemplate = parser.parseGenerics(context, context)
	}

	// Eat the block
	body := parser.parseBlock(ast, context, TokenEnum)

	// Update this in closing.
	enum.Children = body
	enum.Variants = uint32(len(body.Children))

	// If this has less than 1 child, panic.
	if enum.Variants < 1 {
		config.PrintCompilerError(parser.File, "An enum must have at least 1 variant.", int(token.Line), int(token.Column))
	}

	// Return this.
	return ast
}

// Helper function used to parse the value of a given enum variant. Enum variants are represented as
// variable declarations. Sort of.
func (parser *LmkParser) parseEnumVariant(enum *LmkAst) *LmkAst {
	token := parser.eat(TokenIdentifier, "an identifier unique to this enum variant that denotes its name")
	ast := InitAST(AST_EnumVariant, enum.Context, enum, token.Line, token.Column)

	// Moving forward, configure the data type.
	rawValue := ast.AsEnumVariant()
	rawValue.DataType = initDataType(enum.Id, int(ast.Line), int(ast.Column))
	rawValue.DataType.TypeData = enum
	rawValue.DataType.Typename = enum.Alias
	rawValue.DataType.ValueType = ValueType_Concrete

	// Describe the AST.
	ast.Id = token.Value
	ast.setAlias(enum)

	// If this is some special identifier....
	if !IsLegalIdentifier(token.Value) {
		if enum.Context.Alias != ast.GetExpectedLocation() {
			config.PrintCompilerError(parser.File, fmt.Sprintf("Illegal identifier. The identifier '%s' is reserved for use in '%s' but found '%s'. This distribution of the Landmark development environment does not follow the required standards.", token.Value, ast.GetExpectedLocation(), enum.Context.Alias), int(token.Line), int(token.Column))
		}

		// This class is now a native class.
		ast.Flags |= ASTFlag_Native
	}

	//? Move forward...
	token = parser.next()

	//? If this is not a parametric enum...
	if token.TokenType != TokenLParen {
		return ast
	}

	parser.eat(TokenLParen, "a left parenthesis to signify the start of the parameters of this parametric enum variant")

	for token.TokenType != TokenRParen {
		rawValue.AddParameter(parser.parseTypeIdentifier(enum, enum.Context))
		token = parser.next()

		if token.TokenType != TokenRParen {
			parser.eat(TokenComma, "comma while parsing parameters of a parametric enum variant")
			token = parser.next()
		}
	}

	parser.eat(TokenRParen, "a right parenthesis to signify the end of the parameters of a parametric enum literal")

	return ast
}

// Helper function used to parse something that we expect to find in the body of an enum.
func (parser *LmkParser) parseEnumBody(enum *LmkAst, context *LmkAst, scope uint32) *LmkAst {
	var ast *LmkAst = nil
	token := parser.next()

	//? If this is an annotation
	switch token.TokenType {
	case TokenAnnotation:
		attributes := parser.parseAttributeReferences(enum, context)
		ast = parser.parseEnumBody(enum, context, scope)
		ast.Attributes = attributes
	case TokenScopeNamespace:
		scope := uint32(0)
		parser.eat(TokenScopeNamespace, "eating scope for enum element")

		// If this is internal...
		if token.Value == "internal" {
			scope = ASTScope_Internal
		} else {
			scope = ASTScope_Declared
		}

		// Then we parse this one.
		ast = parser.parseEnumBody(enum, context, scope)
	case TokenIdentifier:
		ast = parser.parseEnumVariant(enum)
		token = parser.next()

		// If this is not a right brace, it must be a comma
		if token.TokenType != TokenRBrace {
			parser.eat(TokenComma, "comma while parsing enum declaration")
		}
	default:
		ast = parser.parseFunctionDeclaration(enum, enum.Context, 0, 0)
	}

	// Add up whatever scope we pass over into this one.
	ast.Scope |= scope

	// Return this one.
	return ast
}

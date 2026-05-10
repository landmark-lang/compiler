package parser

import (
	"fmt"
	"lmc/config"
)

// Helper function used to parse the implementation of a base on a class in order to implement its structure.
func (parser *LmkParser) parseBaseImplementation(context *LmkAst, flags uint32, scope uint32) *LmkAst {
	parser.eat(TokenImplement, "expected `impl` from and we did not find it to eat")
	token := parser.next()

	// This is fine.
	ast := InitAST(AST_BaseImplementation, context, context, token.Line, token.Column)
	impl := ast.AsBaseImplementation()

	// Bind the scope and flags.
	ast.Scope = scope
	ast.Flags = flags

	//? First, parse the base declaration.
	impl.Base = parser.parseTypeIdentifier(context, context)

	// Validate that this is a concrete type that specifies its own name.
	if impl.Base.ValueType != ValueType_Concrete || impl.Base.Id == "Self" {
		config.PrintCompilerError(parser.File, fmt.Sprintf("Unexpected identifier '%s'. That symbol name does not denote a base therefore it cannot be utilized in a impl-for block.", token.Value), int(token.Line), int(token.Column))
	}

	// Parse the `for` token.
	parser.eat(TokenFor, "the 'for' token to compete the base implementation expression")
	token = parser.next()

	//? Second, parse the class identifier.
	impl.Class = parser.parseTypeIdentifier(context, context)

	// Validate that this is a concrete type that specifies its own name.
	if impl.Class.ValueType != ValueType_Concrete || impl.Class.Id == "Self" {
		config.PrintCompilerError(parser.File, fmt.Sprintf("Unexpected identifier '%s'. That symbol name does not denote a class therefore it cannot be utilized in a impl-for block.", token.Value), int(token.Line), int(token.Column))
	}

	// Move this forward.
	token = parser.next()

	//? If at an easy end, use it.
	if token.TokenType == TokenSemicolon {
		parser.parseEndOfStatement()
	} else {
		impl.Children = parser.parseBlock(ast, context, TokenClass)
	}

	// Return this.
	return ast
}

// Helper function used to parse the declaration of a base.
func (parser *LmkParser) parseBaseDeclaration(context *LmkAst, flags uint32, scope uint32) *LmkAst {
	// Eat this.
	parser.eat(TokenBase, "the \"base\" token to signify the start of the declaration of a base")

	// We should have our identifier.
	token := parser.eat(TokenIdentifier, "a valid identifier that denotes the name of this base that is being declared")

	// Create the AST.
	ast := InitAST(AST_BaseDeclaration, context, context, token.Line, token.Column)
	baseValue := ast.AsBase()
	ast.Id = token.Value
	baseValue.Identifier = token.Value
	ast.setAlias(context)

	// We check if it has any class level access modifiers...
	if (scope&ASTScope_Public + scope&ASTScope_Exclusive + scope&ASTScope_Classified) != 0 {
		config.PrintCompilerError(parser.File, "A base cannot be annotated with any class-level modifiers.", int(token.Line), int(token.Column))
	}

	// This is fine.
	if !IsLegalIdentifier(token.Value) {
		if context.Alias != ast.GetExpectedLocation() {
			config.PrintCompilerError(parser.File, fmt.Sprintf("Illegal identifier. The identifier '%s' is reserved for use in '%s' but found '%s'. This distribution of the Landmark development environment does not follow the required standards.", token.Value, context.Alias, ast.GetExpectedLocation()), int(token.Line), int(token.Column))
		}

		// This is native
		ast.Flags |= ASTFlag_Native
	}

	// Bind the scope and flags...
	ast.Scope = scope
	ast.Flags = flags

	// Move forward.
	token = parser.next()

	//? If this is a generic type...
	if token.TokenType == TokenLBracket {
		// Parse the template.
		baseValue.GenericTemplate = parser.parseGenerics(ast, context)
		token = parser.next()
	}

	//? Next, we parse the body of this base.
	if token.TokenType == TokenSemicolon {
		parser.eat(TokenSemicolon, "the ';' token to signify the end of the base declaration")
	} else {
		//? Then we assume this is a block.
		baseValue.Children = parser.parseBlock(ast, context, TokenBase)
	}

	// Return this one.
	return ast
}

// Helper function used to parse the body of a base.
func (parser *LmkParser) parseBaseBody(base *LmkAst, context *LmkAst, passedFlags uint32) *LmkAst {
	flags, scope := parser.eatModifiers(base)
	token := parser.next()
	var ast *LmkAst = nil

	if token.TokenType == TokenAnnotation {
		attributes := parser.parseAttributeReferences(base, context)
		ast = parser.parseBaseBody(base, context, flags)
		ast.Attributes = attributes
	} else {
		ast = parser.parseFunctionDeclaration(base, context, flags, scope)
	}

	// Now, we move forward.
	ast.Flags = flags | passedFlags
	ast.Scope = scope

	// Return this.
	return ast
}

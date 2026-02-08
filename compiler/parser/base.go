package parser

import (
	"fmt"
	"lmc/config"
)

// Helper function used to parse the implementation of a base on a class in order to implement its structure.
func (lmkParser *LmkParser) parseBaseImplementation(context *LmkAst, flags uint32, scope uint32) *LmkAst {
	lmkParser.eat(TokenImplement, "expected `impl` from and we did not find it to eat")
	token := lmkParser.next()

	// This is fine.
	ast := InitAST(AST_BaseImplementation, context, context, token.Line, token.Column)
	impl := ast.AsBaseImplementation()

	// Bind the scope and flags.
	ast.Scope = scope
	ast.Flags = flags

	//? First, parse the base declaration.
	impl.Base = lmkParser.parseTypeIdentifier(context, context)

	// Validate that this is a concrete type that specifies its own name.
	if impl.Base.ValueType != ValueType_Concrete || impl.Base.Id == "Self" {
		config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Unexpected identifier '%s'. That symbol name does not denote a base therefore it cannot be utilized in a impl-for block.", token.Value), int(token.Line), int(token.Column))
	}

	// Parse the `for` token.
	lmkParser.eat(TokenFor, "the 'for' token to compete the base implementation expression")
	token = lmkParser.next()

	//? Second, parse the class identifier.
	impl.Class = lmkParser.parseTypeIdentifier(context, context)

	// Validate that this is a concrete type that specifies its own name.
	if impl.Class.ValueType != ValueType_Concrete || impl.Class.Id == "Self" {
		config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Unexpected identifier '%s'. That symbol name does not denote a class therefore it cannot be utilized in a impl-for block.", token.Value), int(token.Line), int(token.Column))
	}

	//? Third, validate the generics to ensure consistency
	if impl.Class.Template != nil && impl.Class.Template.UnsatisfiedEntries != impl.Base.Template.UnsatisfiedEntries && impl.Class.Template.UnsatisfiedEntries != 0 {
		config.PrintCompilerError(lmkParser.File, fmt.Sprintf("The base '%s' does not have the name number of unsatisfied template types with the class '%s' in this base implementation (found %d but expected %d). When handling generic types, not only must the base must have the same number of unsatisfied generic types with the class but it is also required that the names of the generic types in the base match that used when declaring the class as applicable.", impl.Base.Id, impl.Class.Id, impl.Class.Template.UnsatisfiedEntries, impl.Base.Template.UnsatisfiedEntries), int(token.Line), int(token.Column))
	}

	//? Fourth, confirm if the base you are implementing is Box.
	if impl.Base.Id == "Box" && (impl.Class.Template == nil || len(impl.Class.Template.List) > 1) {
		config.PrintCompilerError(lmkParser.File, "No class is allowed to inherit from the 'std::lmk::base::Box' type if it is not a generic class that has just 1 overridable type.", int(token.Line), int(token.Column))
	}

	// Move this forward.
	token = lmkParser.next()

	//? If at an easy end, use it.
	if token.TokenType == TokenSemicolon {
		lmkParser.parseEndOfStatement()
	} else {
		impl.Children = lmkParser.parseBlock(ast, context, TokenClass)
	}

	// Return this.
	return ast
}

// Helper function used to parse the declaration of a base.
func (lmkParser *LmkParser) parseBaseDeclaration(context *LmkAst, flags uint32, scope uint32) *LmkAst {
	// Eat this.
	lmkParser.eat(TokenBase, "the \"base\" token to signify the start of the declaration of a base")

	// We should have our identifier.
	token := lmkParser.eat(TokenIdentifier, "a valid identifier that denotes the name of this base that is being declared")

	// Create the AST.
	ast := InitAST(AST_BaseDeclaration, context, context, token.Line, token.Column)
	baseValue := ast.AsBase()
	ast.Id = token.Value
	baseValue.Identifier = token.Value
	ast.setAlias(context)

	// We check if it has any class level access modifiers...
	if (scope&ASTScope_Public + scope&ASTScope_Exclusive + scope&ASTScope_Classified) != 0 {
		config.PrintCompilerError(lmkParser.File, "A base cannot be annotated with any class-level modifiers.", int(token.Line), int(token.Column))
	}

	// This is fine.
	if !IsLegalIdentifier(token.Value) {
		if context.Alias != ast.GetExpectedLocation() {
			config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Illegal identifier. The identifier '%s' is reserved for use in '%s' but found '%s'. This distribution of the Landmark development environment does not follow the required standards.", token.Value, context.Alias, ast.GetExpectedLocation()), int(token.Line), int(token.Column))
		}

		// This is native
		ast.Flags |= ASTFlag_Native
	}

	// Bind the scope and flags...
	ast.Scope = scope
	ast.Flags = flags

	// Move forward.
	token = lmkParser.next()

	//? If this is a generic type...
	if token.TokenType == TokenLBracket {
		// Parse the template.
		baseValue.GenericTemplate = lmkParser.parseGenerics(ast, context)
		token = lmkParser.next()
	}

	//? Next, we parse the body of this base.
	if token.TokenType == TokenSemicolon {
		lmkParser.eat(TokenSemicolon, "the ';' token to signify the end of the base declaration")
	} else {
		//? Then we assume this is a block.
		baseValue.Children = lmkParser.parseBlock(ast, context, TokenBase)
	}

	// Return this one.
	return ast
}

// Helper function used to parse the body of a base.
func (lmkParser *LmkParser) parseBaseBody(base *LmkAst, context *LmkAst, passedFlags uint32) *LmkAst {
	flags, scope := lmkParser.eatModifiers(base)
	token := lmkParser.next()
	var ast *LmkAst = nil

	if token.TokenType == TokenAnnotation {
		attributes := lmkParser.parseAttributeReferences(context)
		ast = lmkParser.parseBaseBody(base, context, flags)
		ast.Attributes = attributes
	} else {
		ast = lmkParser.parseFunctionDeclaration(base, context, flags, scope)
	}

	// Now, we move forward.
	ast.Flags = flags | passedFlags
	ast.Scope = scope

	// Return this.
	return ast
}

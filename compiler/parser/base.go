package parser

import (
	"fmt"
	"lmc/config"
)

// Helper function used to parse the implementation of a base on a class in order to implement its structure.
func (lmkParser *LmkParser) parseBaseImplementation(context *LmkAst, flags uint32, scope uint32) *LmkAst {
	token := lmkParser.eat(TokenImplement, "")

	// This is fine.
	ast := InitAST(AST_BaseImplementation, context, context, token.Line, token.Column)

	// Bind the scope and flags.
	ast.Scope = scope
	ast.Flags = flags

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
	if token.TokenType == TokenLesser {
		// Parse the template.
		baseValue.GenericTemplate = lmkParser.parseTemplateDeclaration(ast, context)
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
	flags, scope := lmkParser.eatModifiers(context)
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

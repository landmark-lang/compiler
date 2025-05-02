package parser

import (
	"fmt"
	"lmc/config"
)

// Used to parse the declaration of a class
func (lmkParser *LmkParser) parseClassDeclaration(context *LmkAst, flags uint32, scope uint32) *LmkAst {
	// Eat this.
	lmkParser.eat(TokenClass, "the \"class\" token to signify the start of the declaration of a class")

	// We should have our identifier.
	token := lmkParser.next()

	// If this is the `fn` token.
	if token.TokenType == TokenFunction {
		token = lmkParser.eat(TokenFunction, "a valid identifier that denotes the name of this base that is being declared")
	} else if token.TokenType == TokenTuple {
		token = lmkParser.eat(TokenTuple, "a valid identifier that denotes the name of this base that is being declared")
	} else {
		token = lmkParser.eat(TokenIdentifier, "a valid identifier that denotes the name of this base that is being declared")
	}

	// Create the AST.
	ast := InitAST(AST_ClassDeclaration, context, context, token.Line, token.Column)
	ast.Id = token.Value
	ast.setAlias(context)

	// We check if it has any class level access modifiers...
	if (scope&ASTScope_Public + scope&ASTScope_Exclusive + scope&ASTScope_Classified) != 0 {
		config.PrintCompilerError(lmkParser.File, "A class cannot be annotated with any class-level modifiers.", int(token.Line), int(token.Column))
	}

	// Check for the state of the identifier.
	if !IsLegalIdentifier(token.Value) {
		if context.Alias != ast.GetExpectedLocation() {
			config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Illegal identifier. The identifier '%s' is reserved for use in '%s' but found '%s'. This distribution of the Landmark development environment does not follow the required standards.", token.Value, ast.GetExpectedLocation(), context.Alias), int(token.Line), int(token.Column))
		}

		// This class is now a native class.
		ast.Flags |= ASTFlag_Native

		// If this is a reference class.
		switch token.Value {
		case "any", "ByteArray", "Ref":
			ast.Flags |= ASTFlag_Reference
		default:
			break
		}
	}

	// Bind the scope and flags...
	ast.Scope = scope
	ast.Flags |= flags

	// This is fine.
	rawClass := ast.AsClass()

	// Now, we start mutating this class.
	rawClass.Identifier = token.Value

	// Move to the next token.
	token = lmkParser.next()

	// Let's move forward....
	if token.TokenType == TokenLesser {
		rawClass.GenericTemplate = lmkParser.parseTemplateDeclaration(ast, context)
		token = lmkParser.next()
	}

	// If this is a semicolon
	if token.TokenType == TokenSemicolon {
		lmkParser.parseEndOfStatement()
	} else {
		rawClass.Children = lmkParser.parseBlock(ast, context, TokenClass)
	}

	// Return this one.
	return ast
}

// Helper function used to parse the declaration of a class.
func (lmkParser *LmkParser) parseClassBody(class *LmkAst, context *LmkAst, scope uint32) *LmkAst {
	return nil
}

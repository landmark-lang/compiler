package parser

import (
	"fmt"
	"lmc/config"
	"slices"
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
		case "any", "ByteArray", "Ref", "Context":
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
	if token.TokenType == TokenLBracket {
		rawClass.GenericTemplate = lmkParser.parseGenerics(ast, context)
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

// Helper function used to parse the declaration of a field inside of a class.
func (lmkParser *LmkParser) parseFieldDeclaration(class *LmkAst, context *LmkAst) *LmkAst {
	token := lmkParser.next()

	//? If this should not have any fields.
	if class.IsNumberType() || slices.Contains([]string{"any", "boolean", "fn", "tuple", "ByteArray", "Ref"}, class.Id) {
		config.PrintCompilerError(lmkParser.File, fmt.Sprintf("The class '%s' is not allowed to have any fields. If you need fields for this, consider creating a wrapper class with one of the fields being an instance of '%s'.", class.Alias, class.Alias), int(token.Line), int(token.Column))
	}

	//? Our ast.
	ast := InitAST(AST_VariableDeclaration, context, class, token.Line, token.Column)
	declaration := ast.AsVariable()

	// Eat this.
	token = lmkParser.eat(TokenIdentifier, "an identifier to accompany this field declaration")

	//? Move forward.
	lmkParser.eat(TokenColon, "a colon before the type of this field")

	// After the type...
	ast.Id = token.Value
	declaration.DataType = lmkParser.parseTypeIdentifier(context, context)
	token = lmkParser.next()

	//? If there was no type defined...
	if declaration.DataType == nil {
		config.PrintCompilerError(lmkParser.File, fmt.Sprintf("There name '%s' does not denote any type declared at this scope.", token.Value), int(token.Line), int(token.Column))
	}

	//? Finishing touches.
	ast.setAlias(class)
	ast.SymbolType = ASTSymbol_Field

	lmkParser.parseEndOfStatement()
	return ast
}

// Helper function used to parse the declaration of a class.
func (lmkParser *LmkParser) parseClassBody(class *LmkAst, context *LmkAst, passedScope uint32) *LmkAst {
	flags, scope := lmkParser.eatModifiers(class)
	token := lmkParser.next()
	var ast *LmkAst = nil

	if token.TokenType == TokenAnnotation {
		attributes := lmkParser.parseAttributeReferences(context)
		ast = lmkParser.parseClassBody(class, context, passedScope)
		ast.Attributes = attributes
	} else if token.TokenType == TokenIdentifier {
		ast = lmkParser.parseFieldDeclaration(class, context)
	} else {
		ast = lmkParser.parseFunctionDeclaration(class, context, flags, passedScope)
	}

	// Now, we move forward.
	ast.Flags = flags
	ast.Scope = scope | passedScope

	// Return this.
	return ast
}

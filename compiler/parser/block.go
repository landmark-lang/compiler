package parser

import (
	"fmt"
	"lmc/config"
)

func (lmkParser *LmkParser) parseBlock(parent *LmkAst, context *LmkAst, entityType LmkTokenType) *LmkBlock {
	block := InitBlock()
	lmkParser.eat(TokenLBrace, "a left curly brace '{' to mark the start of the body of this class")

	// Look ahead a little.
	token := lmkParser.next()

	// If this is a class, we look out for constructors, function definitions, field definitions, and so on.
	for token.TokenType != TokenRBrace {
		var ast *LmkAst = nil

		//? Parse the thing we are focusing on here.
		switch entityType {
		case TokenEnum:
			ast = lmkParser.parseEnumBody(parent, context, 0)
		case TokenBase:
			ast = lmkParser.parseBaseBody(parent, context, 0)
		case TokenClass:
			ast = lmkParser.parseClassBody(parent, context, 0)
		default:
			ast = lmkParser.parseStatementInFunction(parent, context, 0)
		}

		//? If this is not defined.
		if ast == nil {
			config.PrintCompilerError(lmkParser.File, "Invalid entity type for block parsing", int(token.Line), int(token.Column))
		}

		//? Append like so.
		block.AddChild(ast)

		// Compare what we are looking for in this entity type to what we are seeing here.
		token = lmkParser.next()
	}

	// Now, eat the closing brace.
	lmkParser.eat(TokenRBrace, "a right curly brace '}' to mark the end of the body of this class declaration")

	// Return the block
	return block
}

func (lmkParser *LmkParser) parseVariableDeclaration(parent *LmkAst, context *LmkAst) *LmkAst {
	lmkParser.eat(TokenLet, "the 'let' keyword to declare a variable")

	token := lmkParser.next()
	ast := InitAST(AST_VariableDeclaration, context, parent, token.Line, token.Column)
	variable := ast.AsVariable()

	if token.TokenType == TokenMutable {
		lmkParser.eat(TokenMutable, "ERROR in lmkParser.parseVariableDeclaration")
		ast.Flags |= ASTFlag_Mutable
		token = lmkParser.next()
	}

	token = lmkParser.eat(TokenIdentifier, "the identifier of this variable")
	ast.Id = token.Value
	ast.setAlias(parent)

	if !IsLegalIdentifier(ast.Id) {
		if context.Alias != ast.GetExpectedLocation() {
			config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Illegal identifier. The identifier '%s' is reserved for use in '%s' but found '%s'. This distribution of the Landmark development environment does not follow the required standards.", token.Value, ast.GetExpectedLocation(), context.Alias), int(token.Line), int(token.Column))
		}

		// This class is now a native class.
		ast.Flags |= ASTFlag_Native
	}

	token = lmkParser.next()

	if token.TokenType == TokenColon {
		lmkParser.eat(TokenColon, "a colon ':' to separate the identifier of this variable from its type")
		variable.DataType = lmkParser.parseTypeIdentifier()
		token = lmkParser.next()
	}

	if token.TokenType == TokenAssignEqual {
		lmkParser.eat(TokenAssignEqual, "an equal sign '=' to separate the identifier of this variable from its initializer")
		variable.InitialValue = lmkParser.parseExpression(ast, context)
		token = lmkParser.next()
	}

	if variable.DataType == nil && variable.InitialValue == nil {
		config.PrintCompilerError(lmkParser.File, "A variable declaration must have either a type annotation or an initializer.", int(token.Line), int(token.Column))
	}

	lmkParser.parseEndOfStatement()
	return ast
}

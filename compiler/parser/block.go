package parser

import "lmc/config"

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
	return nil
}

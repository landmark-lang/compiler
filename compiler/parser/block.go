package parser

func (lmkParser *LmkParser) parseBlock(context *LmkAst, entityType LmkTokenType) *LmkBlock {
	block := InitBlock()
	lmkParser.eat(TokenLBrace, "a left curly brace '{' to mark the start of the body of this class")

	// Look ahead a little.
	token := lmkParser.next()

	// If this is a class, we look out for constructors, function definitions, field definitions, and so on.
	for token.TokenType != TokenRBrace {
		//? If this is supposed to parse the contents of an enum...
		if entityType == TokenEnum {
			block.Children = append(block.Children, lmkParser.parseEnumBody(context, 0))
		}

		// Compare what we are looking for in this entity type to what we are seeing here.
		token = lmkParser.next()
	}

	// Now, eat the closing brace.
	lmkParser.eat(TokenRBrace, "a right curly brace '}' to mark the end of the body of this class declaration")

	// Return the block
	return block
}

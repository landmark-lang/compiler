package parser

func (lmkParser *LmkParser) parseBlock(entityType LmkTokenType) *LmkBlock {
	block := InitBlock()
	lmkParser.eat(TokenLBrace, "a left curly brace '{' to mark the start of the body of this class")

	// Look ahead a little.
	token := lmkParser.next()

	// If this is a class, we look out for constructors, function definitions, field definitions, and so on.
	for token.TokenType != TokenRBrace {
		// TODO: Dummy code that just exists to let the compiler pass this phase at the moment.
		token = lmkParser.eat(token.TokenType, "???")

		// Compare what we are looking for in this entity type to what we are seeing here.
	}

	// Now, eat the closing brace.
	lmkParser.eat(TokenRBrace, "a right curly brace '}' to mark the end of the body of this class declaration")

	// Return the block
	return block
}

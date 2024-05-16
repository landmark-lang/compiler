package parser

import (
	"fmt"
	"lmc/config"
)

// Utility function used to terminate parsing because we found BS in a namespace.
func (lmkParser *LmkParser) terminateBecauseOfUnexpectedToken(token *LmkToken) {
	config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Unexpected token '%s' in a namespace body. Expected a function, class, enum, base, attribute, or variable declaration; a base implementation; or an include type statement.", token.Value), int(token.Line), int(token.Column))
}

// Helper function used to parse an include statement.
func (lmkParser *LmkParser) parseImportDirective(context *LmkAst) {
	token := lmkParser.eat(TokenInclude, "an 'import' token.")

	config.PrintWarning(fmt.Sprintf("%s of %s", token.Value, context.Alias))
}

// Helper function used to declare the alias of a type.
func (lmkParser *LmkParser) parseTypeAlias(context *LmkAst) {
	// TODO: Actually do something meaningful here.
}

// Utility function used to parse all other kinds of statements that would be in a namespace.
func (lmkParser *LmkParser) parseStatementInNamespace(context *LmkAst) *LmkAst {
	fmt.Printf("Context: %s\n", context.Alias)
	return nil
}

/** Utility function used to parse a namespace using its ID. It is worth noting that this simplifies the process a whole lot. */
func (lmkParser *LmkParser) parseNamespace(namespaceId string) *LmkAst {
	ast := InitAST(AST_Namespace, nil, nil, 1, 1)

	//? Save the alias.
	ast.Alias = namespaceId
	ast.Source = lmkParser.File

	// Get the current token.
	token := lmkParser.peek(1)

	//? While this is not the end of the file...
	for token.TokenType != TokenEof {
		if token.TokenType == TokenInclude {
			lmkParser.parseImportDirective(ast)
		} else if token.TokenType == TokenImplement {
			lmkParser.parseBaseImplementation(ast)
		} else if token.TokenType == TokenTypename {
			lmkParser.parseTypeAlias(ast)
		} else {
			child := lmkParser.parseStatementInNamespace(ast)

			//? If this failed.
			if child == nil {
				lmkParser.terminateBecauseOfUnexpectedToken(token)
			}

			//? Add a child as necessary.
			ast.AsNamespace().Children.AddChild(child)
		}

		// Move to the next token.
		token = lmkParser.peek(1)
	}

	// Return AST.
	return ast
}

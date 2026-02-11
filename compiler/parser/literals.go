package parser

func (parser *LmkParser) parseFunctionLiteral(parent *LmkAst, context *LmkAst) *LmkAst {
	panic("Not implemented yet.")
}

func (parser *LmkParser) parseArrayLiteral(parent *LmkAst, context *LmkAst) *LmkAst {
	panic("Not implemented yet.")
}

func (parser *LmkParser) parseTupleLiteral(parent *LmkAst, context *LmkAst) *LmkAst {
	panic("Not implemented yet.")
}

func (parser *LmkParser) parseObjectLiteral(parent *LmkAst, context *LmkAst) *LmkAst {
	token := parser.next()
	dataType := parser.parseTypeIdentifier(parent, context)
	parser.eat(TokenLBrace, "Expected '{' to start object literal.")

	ast := InitAST(AST_ObjectLiteral, context, parent, token.Line, token.Column)
	objLiteral := ast.AsObjectLiteral()
	objLiteral.DataType = dataType
	token = parser.next()

	for token.TokenType != TokenRBrace {
		token = parser.eat(TokenIdentifier, "an identifier to denote the name of the property in the object literal.")
		propName := token.Value

		parser.eat(TokenColon, "Expected ':' after property name in object literal.")
		objLiteral.AddProperty(propName, parser.parseExpression(parent, context))

		token = parser.next()
		if token.TokenType != TokenRBrace {
			parser.eat(TokenComma, "Expected ',' to separate properties in object literal.")
			token = parser.next()
		}
	}

	parser.eat(TokenRBrace, "Expected '}' to end object literal.")

	return ast
}

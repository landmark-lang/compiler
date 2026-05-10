package parser

import (
	"fmt"
	"lmc/config"
)

func (parser *LmkParser) parseFunctionLiteral(parent *LmkAst, context *LmkAst) *LmkAst {
	token := parser.eat(TokenFunction, "the `fn` keyword for the start of this function literal")

	// Create the AST.
	ast := InitAST(AST_FunctionDeclaration, context, parent, token.Line, token.Column)
	function := ast.AsFunction()

	// This is fine.
	if !IsLegalIdentifier(ast.Id) {
		if context.Alias != ast.GetExpectedLocation() {
			config.PrintCompilerError(parser.File, fmt.Sprintf("Illegal identifier. The identifier '%s' is reserved for use in '%s' but found '%s'. This distribution of the Landmark development environment does not follow the required standards.", token.Value, ast.GetExpectedLocation(), context.Alias), int(token.Line), int(token.Column))
		}

		// This class is now a native class.
		ast.Flags |= ASTFlag_Native
	}

	// Eat the opening parenthesis and move forward.
	parser.eat(TokenLParen, "an opening parenthesis to start the argument list of this function.")
	token = parser.next()

	// Consuming arguments.
	for token.TokenType != TokenRParen {
		// Do it like this.
		param := InitAST(AST_VariableDeclaration, context, ast, token.Line, token.Column)
		value := param.AsVariable()
		param.Scope |= ASTScope_Local
		param.Flags |= ASTFlag_Final

		// Eat the identifier and handle the naming.
		token = parser.eat(TokenIdentifier, "a valid identifier that denotes the name of a function parameter")
		param.Id = token.Value
		param.setAlias(ast)

		// Eat a colon.
		parser.eat(TokenColon, "a colon that would have been before the type of this parameter")
		token = parser.next()

		//? If this is a mutable function parameter
		if token.TokenType == TokenMutable {
			parser.eat(TokenMutable, "the `mut` keyword while parsing a function parameter")
			param.Flags |= ASTFlag_Mutable
			token = parser.next()
		}

		//? If this is a reference type function parameter
		if token.TokenType == TokenReference {
			parser.eat(TokenReference, "the `ref` keyword while parsing a function parameter")
			param.Flags |= ASTFlag_Reference
		}

		//? Parse the data type.
		value.DataType = parser.parseTypeIdentifier(parent, context)
		token = parser.next()

		//? If there is no data type set here...
		if value.DataType == nil {
			config.PrintCompilerError(parser.File, "This symbol does not denote a type", int(token.Line), int(token.Column))
		}

		// Add the
		function.Identifier.addArg(param)

		// If this is not a closing parenthesis, then eat the comma
		if token.TokenType != TokenRParen {
			parser.eat(TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.")
			token = parser.next()
		}
	}

	// Eat the closing parenthesis
	parser.eat(TokenRParen, "a right parenthesis ')' to close up the list of parameters in the function")
	token = parser.next()

	// If this has more parameters than is logically necessary...
	if len(function.Identifier.Args) > 255 {
		config.PrintCompilerError(parser.File, "A single function is only allowed to have up to 255 parameters (which is a pretty high upper limit).", int(ast.Line), int(ast.Column))
	}

	//? Does this have a type?
	if token.TokenType == TokenColon {
		parser.eat(TokenColon, "a colon before the type of this function")
		function.ReturnType = parser.parseTypeIdentifier(parent, context)
		token = parser.next()
	} else {
		function.ReturnType = initDataType("fn", int(ast.Line), int(ast.Column))
		function.ReturnType.ValueType = ValueType_Concrete
	}

	//? If this is the left brace.
	switch token.TokenType {
	case TokenLBrace:
		function.Children = parser.parseBlock(ast, context, TokenFunction)
	case TokenSemicolon:
		parser.parseEndOfStatement()
	case TokenArrow:
		parser.eat(TokenArrow, "the '=>' token to signify that this function is an expression-bodied function")
		returnValue := parser.parseStatementInFunction(parent, context, 0)

		returnAst := InitAST(AST_Directive, context, parent, token.Line, token.Column)
		directive := returnAst.AsDirective()
		directive.Type = ASTDirective_Return
		directive.Arg1 = returnValue

		function.Children = InitBlock()
		function.Children.AddChild(returnAst)
	default:
		function.Children = InitBlock()
		function.Children.AddChild(parser.parseStatementInFunction(ast, context, 0))
	}

	// Return this one.
	return ast
}

func (parser *LmkParser) parseListLiteral(parent *LmkAst, context *LmkAst) *LmkAst {
	token := parser.next()

	ast := InitAST(AST_ListLiteral, context, parent, token.Line, token.Column)
	list := ast.AsListLiteral()
	list.DataType = parser.parseTypeIdentifier(parent, context)

	parser.eat(TokenLBrace, "an opening brace for the start of this list literal")

	token = parser.next()

	for token.TokenType != TokenRBrace {
		list.AddElement(parser.parseComplexExpression(parent, context))
		token = parser.next()

		if token.TokenType != TokenRBrace {
			parser.eat(TokenComma, "a comma to separate the elements inside of this list literal")
			token = parser.next()
		}
	}

	parser.eat(TokenRBrace, "a closing brace for the end of this list literal")
	return ast
}

func (parser *LmkParser) parseTupleLiteral(parent *LmkAst, context *LmkAst) *LmkAst {
	token := parser.eat(TokenTuple, "the tuple keyword for the start of this tuple literal")
	parser.eat(TokenLParen, "an opening bracket for the start of this tuple literal")
	ast := InitAST(AST_TupleLiteral, context, parent, token.Line, token.Column)
	array := ast.AsListLiteral()
	token = parser.next()

	for token.TokenType != TokenRParen {
		array.AddElement(parser.parseComplexExpression(parent, context))
		token = parser.next()

		if token.TokenType != TokenRParen {
			parser.eat(TokenComma, "a comma to separate the elements inside of this tuple literal")
			token = parser.next()
		}
	}

	parser.eat(TokenRParen, "a closing parenthesis for the end of this tuple literal")
	return ast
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
		objLiteral.AddProperty(propName, parser.parseComplexExpression(parent, context))

		token = parser.next()
		if token.TokenType != TokenRBrace {
			parser.eat(TokenComma, "Expected ',' to separate properties in object literal.")
			token = parser.next()
		}
	}

	parser.eat(TokenRBrace, "Expected '}' to end object literal.")

	return ast
}

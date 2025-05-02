package parser

import "lmc/config"

func (lmkParser *LmkParser) parseFunctionDeclaration(parent *LmkAst, context *LmkAst, flags uint32, scope uint32) *LmkAst {
	// Eat this.
	lmkParser.eat(TokenFunction, "the \"fn\" token to signify the start of the declaration of a function")

	// We should have our identifier.
	token := lmkParser.eat(TokenIdentifier, "a valid identifier that denotes the name of the function that is being declared")

	// Create the AST.
	ast := InitAST(AST_FunctionDeclaration, parent, context, token.Line, token.Column)
	ast.Id = token.Value
	ast.setAlias(parent)

	// This is fine.

	// Bind the scope and flags...
	ast.Scope = scope
	ast.Flags = flags

	// Return this one.
	return ast
}

func (lmkParser *LmkParser) parseFunctionCall(parent *LmkAst, context *LmkAst, fnCall *LmkFunctionCall) {
	// We should have our identifier.
	token := lmkParser.eat(TokenIdentifier, "a valid identifier that denotes the name of the function that is being called")

	// If this is positively undefined...
	if fnCall == nil {
		config.PrintCompilerError(lmkParser.File, "The function call is not defined.", int(token.Line), int(token.Column))
	}

	// Extract our function identifier.
	fnId := fnCall.FunctionIdentifier
	fnId.Tag = "" + token.Value
	fnId.Uid = "" + token.Value

	// Look ahead.
	token = lmkParser.next()

	// If the next thing is generics...
	if token.TokenType == TokenLesser {
		fnId.Generics = lmkParser.parseTemplateUtilization(parent, context)
	}

	// Eat the opening parenthesis.
	lmkParser.eat(TokenLParen, "the opening parenthesis '(' to signify the start of the function call")
	token = lmkParser.next()

	// While this has not closed...
	for token.TokenType != TokenRParen {
		token = lmkParser.next()

		var flags uint32 = 0

		// Is this a pass by mutable reference?
		if token.TokenType == TokenMutable {
			lmkParser.eat(TokenMutable, "???")
			flags |= ASTFlag_Mutable | ASTFlag_Reference
			token = lmkParser.next()
		}

		// Is this a  pass by reference?
		if token.TokenType == TokenReference {
			lmkParser.eat(TokenReference, "???")
			flags |= ASTFlag_Reference
			token = lmkParser.next()
		}

		// Create the ast for the argument.
		ast := InitAST(AST_FunctionArgument, parent, context, token.Line, token.Column)
		arg := lmkParser.parseExpression(parent, context)

		// If this is undefined...
		if arg == nil {
			config.PrintCompilerError(lmkParser.File, "The argument is not defined.", int(token.Line), int(token.Column))
		}

		// This is fine.
		arg.Flags = flags

		//? If this does not denote a valid argument...
		if arg.isInvalidFunctionArgument() {
			config.PrintCompilerError(lmkParser.File, "Invalid argument value type. Expected a variable, field, function call, or function declaration.", int(token.Line), int(token.Column))
		}

		//? If this was passed as a mutable something and the value is not mutable...
		if (flags&ASTFlag_Mutable) != 0 && (arg.Flags&ASTFlag_Mutable) == 0 {
			config.PrintCompilerError(lmkParser.File, "Invalid argument value type. Expected a mutable reference.", int(token.Line), int(token.Column))
		}

		//? Add this to our list of parameters.
		fnId.Args = append(fnId.Args, ast)
	}

	// Eat the closing parenthesis
	lmkParser.eat(TokenRParen, "the closing parenthesis ')' to signify the end of the function call")
}

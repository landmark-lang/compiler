package parser

import (
	"fmt"
	"lmc/config"
)

func (parser *LmkParser) initFunctionIdentifier(token *LmkToken) *LmkFunctionID {
	fnId := new(LmkFunctionID)
	fnId.Tag = "" + token.Value
	fnId.Uid = "" + token.Value
	fnId.Generics = nil
	fnId.Args = make([]*LmkAst, 0, 4)
	return fnId
}

func (parser *LmkParser) parseFunctionDeclaration(parent *LmkAst, context *LmkAst, flags uint32, scope uint32) *LmkAst {
	// Eat this.
	parser.eat(TokenFunction, "the \"fn\" token to signify the start of the declaration of a function")

	// We should have our identifier.
	token := parser.eat(TokenIdentifier, "a valid identifier that denotes the name of the function that is being declared")

	// Create the AST.
	ast := InitAST(AST_FunctionDeclaration, context, parent, token.Line, token.Column)
	function := ast.AsFunction()
	ast.Id = token.Value
	ast.setAlias(parent)

	// This is fine.
	if !IsLegalIdentifier(ast.Id) {
		if context.Alias != ast.GetExpectedLocation() {
			config.PrintCompilerError(parser.File, fmt.Sprintf("Illegal identifier. The identifier '%s' is reserved for use in '%s' but found '%s'. This distribution of the Landmark development environment does not follow the required standards.", token.Value, ast.GetExpectedLocation(), context.Alias), int(token.Line), int(token.Column))
		}

		// This class is now a native class.
		ast.Flags |= ASTFlag_Native
	}

	// Bind the scope and flags...
	ast.Scope |= scope
	ast.Flags |= flags

	// The parameter we are consuming right now
	index := 0
	foundObject := false

	token = parser.next()

	//? If this has a template declaration
	if token.TokenType == TokenLBracket {
		function.GenericTemplate = parser.parseGenerics(parent, context)
	}

	// Eat the opening parenthesis and move forward.
	parser.eat(TokenLParen, "an opening parenthesis to start the argument list of this function.")
	token = parser.next()

	// Consuming arguments.
	for token.TokenType != TokenRParen {
		// If we find the instance reference that makes this a method
		if index == 0 && (token.TokenType == TokenMutable || token.TokenType == TokenThis) {
			if !parent.IsClassType() {
				config.PrintCompilerError(parser.File, "Found a class method that is not inside of a class or a base. This means that we found syntax that looks like 'this' or 'mut this' outside of a class method.", int(token.Line), int(token.Column))
			}

			// This has become a field declaration
			foundObject = true

			// The parameter
			param := InitAST(AST_VariableDeclaration, context, ast, token.Line, token.Column)
			value := param.AsVariable()
			param.Scope |= ASTScope_Local
			param.Flags |= ASTFlag_Final
			param.Id = "this"

			// This is how we do it then.
			value.DataType = initDataType("Self", int(param.Line), int(param.Column))
			value.DataType.ValueType = ValueType_Concrete
			value.DataType.IsReferenceType = true
			param.Flags |= ASTFlag_Reference

			// Set the alias
			param.setAlias(ast)

			// Eat any potential mutable type declarations.
			if token.TokenType == TokenMutable {
				parser.eat(TokenMutable, "???")
				param.Flags |= ASTFlag_Mutable
			}

			// Eat the 'this' keyword and then advance.
			parser.eat(TokenThis, "the 'this' keyword to refer to the contextual instance of the class or base it resides in")
			token = parser.next()

			// Add the argument
			function.Identifier.addArg(param)

			// If this is not a closing parenthesis, then eat the comma
			if token.TokenType != TokenRParen {
				parser.eat(TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.")
				token = parser.next()
			}

			// Forward.
			index++
			continue
		}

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

		// Forward
		index++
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

	//? If this is not an objective function...
	if !foundObject && parent.IsClassType() {
		flags |= ASTFlag_Static
	}

	// If this is external
	if ast.Flags&ASTFlag_External != 0 {
		parser.parseEndOfStatement()
		return ast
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

func (parser *LmkParser) parseFunctionCall(parent *LmkAst, context *LmkAst) *LmkAst {
	// We should have our identifier.
	token := parser.eat(TokenIdentifier, "a valid identifier that denotes the name of the function that is being called")

	// Create the AST.
	fnId := parser.initFunctionIdentifier(token)
	ast := InitAST(AST_FunctionCall, context, parent, token.Line, token.Column)

	fnCall := ast.AsFunctionCall()
	fnCall.FunctionIdentifier = fnId

	ast.Id = fnCall.FunctionIdentifier.Uid
	ast.setAlias(context)

	// Extract our function identifier.

	// Look ahead.
	token = parser.next()

	// If the next thing is generics...
	if token.TokenType == TokenLBracket {
		generics := parser.parseGenerics(parent, context)

		if generics != nil && generics.IsUnsatisfied() {
			config.PrintCompilerError(parser.File, "The generic parameters provided for this function call do not satisfy the constraints of the function being called.", int(token.Line), int(token.Column))
		}

		fnId.Generics = generics
	}

	// Eat the opening parenthesis.
	parser.eat(TokenLParen, "the opening parenthesis '(' to signify the start of the function call")
	token = parser.next()

	// While this has not closed...
	for token.TokenType != TokenRParen {
		var flags uint32 = 0

		// Is this a pass-by mutable reference?
		if token.TokenType == TokenMutable {
			parser.eat(TokenMutable, "a mutable reference indicator 'mut'")
			flags |= ASTFlag_Mutable | ASTFlag_Reference
			token = parser.next()
		}

		// Is this a pass-by reference?
		if token.TokenType == TokenReference {
			parser.eat(TokenReference, "a reference indicator 'ref'")
			flags |= ASTFlag_Reference
			token = parser.next()
		}

		// Create the ast for the argument.
		ast := InitAST(AST_FunctionArgument, context, parent, token.Line, token.Column)
		arg := parser.parseExpression(parent, context)

		// If this is undefined...
		if arg == nil {
			config.PrintCompilerError(parser.File, "The argument is not defined.", int(token.Line), int(token.Column))
			return nil
		}

		// This is fine.
		arg.Flags = flags

		//? If this does not denote a valid argument...
		if arg.isInvalidFunctionArgument() {
			config.PrintCompilerError(parser.File, "Invalid argument value type. Expected a variable, field, function call, or function declaration.", int(token.Line), int(token.Column))
		}

		//? If this was passed as a mutable something and the value is not mutable...
		if (flags&ASTFlag_Mutable) != 0 && (arg.Flags&ASTFlag_Mutable) == 0 {
			config.PrintCompilerError(parser.File, "Invalid argument value type. Expected a mutable reference.", int(token.Line), int(token.Column))
		}

		//? Add this to our list of parameters.
		ast.AsIdentifier().Tagged = arg
		fnId.addArg(ast)
		token = parser.next()

		//? Then it should be a comma
		if token.TokenType != TokenRParen {
			parser.eat(TokenComma, "a comma ',' to separate the list of arguments for a function call")
			token = parser.next()
		}
	}

	// Eat the closing parenthesis
	parser.eat(TokenRParen, "the closing parenthesis ')' to signify the end of the function call")

	return ast
}

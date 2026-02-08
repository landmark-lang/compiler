package parser

import (
	"fmt"
	"lmc/config"
)

func (lmkParser *LmkParser) initFunctionIdentifier(token *LmkToken) *LmkFunctionID {
	fnId := new(LmkFunctionID)
	fnId.Tag = "" + token.Value
	fnId.Uid = "" + token.Value
	fnId.Generics = nil
	fnId.Args = make([]*LmkAst, 0)
	return fnId
}

func (lmkParser *LmkParser) parseFunctionDeclaration(parent *LmkAst, context *LmkAst, flags uint32, scope uint32) *LmkAst {
	// Eat this.
	lmkParser.eat(TokenFunction, "the \"fn\" token to signify the start of the declaration of a function")

	// We should have our identifier.
	token := lmkParser.eat(TokenIdentifier, "a valid identifier that denotes the name of the function that is being declared")

	// Create the AST.
	ast := InitAST(AST_FunctionDeclaration, context, parent, token.Line, token.Column)
	function := ast.AsFunction()
	ast.Id = token.Value
	ast.setAlias(parent)

	// This is fine.
	if !IsLegalIdentifier(ast.Id) {
		if context.Alias != ast.GetExpectedLocation() {
			config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Illegal identifier. The identifier '%s' is reserved for use in '%s' but found '%s'. This distribution of the Landmark development environment does not follow the required standards.", token.Value, ast.GetExpectedLocation(), context.Alias), int(token.Line), int(token.Column))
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

	token = lmkParser.next()

	//? If this has a template declaration
	if token.TokenType == TokenLBracket {
		function.GenericTemplate = lmkParser.parseGenerics(parent, context)
	}

	// Eat the opening parenthesis and move forward.
	lmkParser.eat(TokenLParen, "an opening parenthesis to start the argument list of this function.")
	token = lmkParser.next()

	// Consuming arguments.
	for token.TokenType != TokenRParen {
		// If we find the instance reference that makes this a method
		if index == 0 && (token.TokenType == TokenMutable || token.TokenType == TokenThis) {
			if parent.Type != AST_BaseDeclaration && parent.Type != AST_ClassDeclaration && parent.Type != AST_EnumDeclaration {
				config.PrintCompilerError(lmkParser.File, "Found a class method that is not inside of a class or a base. This means that we found syntax that looks like 'this' or 'mut this' outside of a class method.", int(token.Line), int(token.Column))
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
			value.DataType = initDataType("Self")
			value.DataType.IsReferenceType = true
			param.Flags |= ASTFlag_Reference

			// Set the alias
			param.setAlias(ast)

			// Eat any potential mutable type declarations.
			if token.TokenType == TokenMutable {
				lmkParser.eat(TokenMutable, "???")
				param.Flags |= ASTFlag_Mutable
			}

			// Eat the this keyword and then advance.
			lmkParser.eat(TokenThis, "the 'this' keyword to refer to the contextual instance of the class or base it resides in")
			token = lmkParser.next()

			// Add the
			function.Identifier.addArg(param)

			// If this is not a closing parenthesis, then eat the comma
			if token.TokenType != TokenRParen {
				lmkParser.eat(TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.")
				token = lmkParser.next()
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
		token = lmkParser.eat(TokenIdentifier, "a valid identifier that denotes the name of a function parameter")
		param.Id = token.Value
		param.setAlias(ast)

		// Eat a colon.
		lmkParser.eat(TokenColon, "a colon that would have been before the type of this parameter")
		token = lmkParser.next()

		//? If this is a mutable function parameter
		if token.TokenType == TokenMutable {
			lmkParser.eat(TokenMutable, "the `mut` keyword while parsing a function parameter")
			param.Flags |= ASTFlag_Mutable
			token = lmkParser.next()
		}

		//? If this is a reference type function parameter
		if token.TokenType == TokenReference {
			lmkParser.eat(TokenReference, "the `ref` keyword while parsing a function parameter")
			param.Flags |= ASTFlag_Reference
		}

		//? Parse the data type.
		value.DataType = lmkParser.parseTypeIdentifier()
		token = lmkParser.next()

		//? If there is no data type set here...
		if value.DataType == nil {
			config.PrintCompilerError(lmkParser.File, "This symbol does not denote a type", int(token.Line), int(token.Column))
		}

		// Add the
		function.Identifier.addArg(param)

		// If this is not a closing parenthesis, then eat the comma
		if token.TokenType != TokenRParen {
			lmkParser.eat(TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.")
			token = lmkParser.next()
		}

		// Forward
		index++
	}

	// Eat the closing parenthesis
	lmkParser.eat(TokenRParen, "a right parenthesis ')' to close up the list of parameters in the function")
	token = lmkParser.next()

	// If this has more parameters than is logically necessary...
	if len(function.Identifier.Args) > 255 {
		config.PrintCompilerError(lmkParser.File, "A single function is only allowed to have up to 255 parameters (which is a pretty high upper limit).", int(ast.Line), int(ast.Column))
	}

	//? Does this have a type?
	if token.TokenType == TokenColon {
		lmkParser.eat(TokenColon, "a colon before the type of this function")
		function.ReturnType = lmkParser.parseTypeIdentifier()
		token = lmkParser.next()
	} else {
		function.ReturnType = initDataType("fn")
		function.ReturnType.ValueType = ValueType_Concrete
	}

	//? If this is not an objective function...
	if !foundObject && (parent.Type == AST_BaseDeclaration || parent.Type == AST_EnumDeclaration || parent.Type == AST_ClassDeclaration) {
		flags |= ASTFlag_Static
	}

	// If this is external
	if ast.Flags&ASTFlag_External != 0 {
		lmkParser.parseEndOfStatement()
		return ast
	}

	//? If this is the left brace.
	switch token.TokenType {
	case TokenLBrace:
		function.Children = lmkParser.parseBlock(ast, context, TokenFunction)
	case TokenSemicolon:
		lmkParser.parseEndOfStatement()
	default:
		function.Children = InitBlock()
		function.Children.AddChild(lmkParser.parseStatementInFunction(ast, context, 0))
	}

	// Return this one.
	return ast
}

func (lmkParser *LmkParser) parseFunctionCall(parent *LmkAst, context *LmkAst) *LmkAst {
	// We should have our identifier.
	token := lmkParser.eat(TokenIdentifier, "a valid identifier that denotes the name of the function that is being called")

	// Create the AST.
	ast := InitAST(AST_FunctionCall, context, parent, token.Line, token.Column)
	fnCall := ast.AsFunctionCall()
	fnCall.FunctionIdentifier = lmkParser.initFunctionIdentifier(token)
	ast.Id = fnCall.FunctionIdentifier.Uid
	ast.setAlias(context)

	// Extract our function identifier.
	fnId := lmkParser.initFunctionIdentifier(token)

	// Look ahead.
	token = lmkParser.next()

	// If the next thing is generics...
	if token.TokenType == TokenLBracket {
		generics := lmkParser.parseGenerics(parent, context)

		if generics != nil && generics.IsUnsatisfied() {
			config.PrintCompilerError(lmkParser.File, "The generic parameters provided for this function call do not satisfy the constraints of the function being called.", int(token.Line), int(token.Column))
		}

		fnId.Generics = generics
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
		ast := InitAST(AST_FunctionArgument, context, parent, token.Line, token.Column)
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

	return ast
}

func (lmkParser *LmkParser) parseStatementInFunction(parent *LmkAst, context *LmkAst, scope int) *LmkAst {
	token := lmkParser.next()
	var ast *LmkAst = nil

	//? If this is an if statement...
	switch token.TokenType {
	case TokenIf:
		// First, eat the `if` token.
		lmkParser.eat(TokenIf, "the 'if' keyword to start an if expression")

		// Next, create the if AST.
		ast = InitAST(AST_If, context, parent, token.Line, token.Column)
		control := ast.AsConditional()

		//? If this failed.
		if control == nil {
			config.PrintCompilerError(lmkParser.File, "Failed to create the if statement.", int(token.Line), int(token.Column))
		}

		control.Condition = lmkParser.parseExpression(parent, context)
		token = lmkParser.next()

		switch token.TokenType {
		case TokenSemicolon:
			lmkParser.eat(TokenSemicolon, "a semicolon to close the body of the if expression")
		case TokenLBrace:
			control.Children = lmkParser.parseBlock(ast, context, TokenFunction)
		default:
			control.Children = InitBlock()
			control.Children.AddChild(lmkParser.parseStatementInFunction(ast, context, TokenFunction))
		}

		//? If there is an else statement...
		token = lmkParser.next()

		if token.TokenType == TokenElse {
			// Eat the else token.
			lmkParser.eat(TokenElse, "the 'else' keyword to start the else branch of this if expression")

			elseBranch := InitAST(AST_Else, context, parent, token.Line, token.Column)
			elseControl := elseBranch.AsConditional()

			//? If this failed.
			if elseBranch == nil {
				config.PrintCompilerError(lmkParser.File, "Failed to create the else branch of this if statement.", int(token.Line), int(token.Column))
			}

			token = lmkParser.next()

			switch token.TokenType {
			case TokenSemicolon:
				lmkParser.eat(TokenSemicolon, "a semicolon to close the body of the else expression")
			case TokenLBrace:
				elseControl.Children = lmkParser.parseBlock(elseBranch, context, TokenFunction)
			default:
				elseControl.Children = InitBlock()
				elseControl.Children.AddChild(lmkParser.parseStatementInFunction(elseBranch, context, TokenFunction))
			}
		}
	case TokenWhen:
		lmkParser.eat(TokenWhen, "the 'when' keyword to start a when expression")

		ast = InitAST(AST_When, context, parent, token.Line, token.Column)
		control := ast.AsConditional()

		//? If this failed.
		if control == nil {
			config.PrintCompilerError(lmkParser.File, "Failed to create the when statement.", int(token.Line), int(token.Column))
		}

		control.Condition = lmkParser.parseExpression(parent, context)

		token = lmkParser.next()

		switch token.TokenType {
		case TokenSemicolon:
			lmkParser.eat(TokenSemicolon, "a semicolon to close the body of the when expression")
		case TokenLBrace:
			control.Children = lmkParser.parseBlock(ast, context, TokenFunction)
		default:
			control.Children = InitBlock()
			control.Children.AddChild(lmkParser.parseStatementInFunction(ast, context, TokenFunction))
		}
	case TokenWhile:
		lmkParser.eat(TokenWhile, "the 'while' keyword to start a while loop")

		ast = InitAST(AST_While, context, parent, token.Line, token.Column)
		control := ast.AsConditional()

		//? If this failed.
		if control == nil {
			config.PrintCompilerError(lmkParser.File, "Failed to create the while statement.", int(token.Line), int(token.Column))
		}

		control.Condition = lmkParser.parseExpression(parent, context)

		token = lmkParser.next()

		switch token.TokenType {
		case TokenSemicolon:
			lmkParser.eat(TokenSemicolon, "a semicolon to close the body of the while loop")
		case TokenLBrace:
			control.Children = lmkParser.parseBlock(ast, context, TokenFunction)
		default:
			control.Children = InitBlock()
			control.Children.AddChild(lmkParser.parseStatementInFunction(ast, context, TokenFunction))
		}
	case TokenForever:
		lmkParser.eat(TokenForever, "the 'forever' keyword to start a forever loop")

		ast = InitAST(AST_Forever, context, parent, token.Line, token.Column)
		control := ast.AsConditional()

		//? If this failed.
		if control == nil {
			config.PrintCompilerError(lmkParser.File, "Failed to create the forever statement.", int(token.Line), int(token.Column))
		}

		token = lmkParser.next()

		switch token.TokenType {
		case TokenSemicolon:
			lmkParser.eat(TokenSemicolon, "a semicolon to close the body of the forever loop")
		case TokenLBrace:
			control.Children = lmkParser.parseBlock(ast, context, TokenFunction)
		default:
			control.Children = InitBlock()
			control.Children.AddChild(lmkParser.parseStatementInFunction(ast, context, TokenFunction))
		}
	case TokenColon:
		lmkParser.eat(TokenColon, "a colon to start a label declaration")
		identifierToken := lmkParser.eat(TokenIdentifier, "a valid identifier to denote the name of this label")
		lmkParser.eat(TokenAssignEqual, "an equal sign to signify the declaration of this label")

		ast = lmkParser.parseStatementInFunction(parent, context, scope)
		conditional := ast.AsConditional()
		conditional.Label = identifierToken.Value
	case TokenLet:
		ast = lmkParser.parseVariableDeclaration(parent, context)
		ast.Scope |= ASTScope_Local
	case TokenReturn:
		lmkParser.eat(TokenReturn, "the 'return' keyword to start a return statement")
		ast = InitAST(AST_Directive, context, parent, token.Line, token.Column)
		directive := ast.AsDirective()

		returnValue := lmkParser.parseExpression(parent, context)
		directive.Type = ASTDirective_Return
		directive.Arg1 = returnValue
		lmkParser.parseEndOfStatement()
	case TokenBreak:
		lmkParser.eat(TokenBreak, "the 'break' keyword to start a break statement")
		ast = InitAST(AST_Directive, context, parent, token.Line, token.Column)
		directive := ast.AsDirective()
		directive.Type = ASTDirective_Break
		token = lmkParser.next()

		if token.TokenType == TokenIdentifier {
			identifier := InitAST(AST_Identifier, context, parent, token.Line, token.Column)
			rawId := identifier.AsIdentifier()
			identifier.Id = token.Value
			directive.Arg1 = identifier

			enclosingLoop := parent.FindParent(func(la *LmkAst) bool {
				isLoop := la.isOfType(AST_While) || la.isOfType(AST_Forever)
				return isLoop && la.AsConditional().Label == identifier.Id
			})

			if enclosingLoop == nil {
				config.PrintCompilerError(lmkParser.File, "Found a break statement with a label, but there are no enclosing loops to break out of.", int(token.Line), int(token.Column))
			}

			rawId.Tagged = enclosingLoop
			lmkParser.eat(TokenIdentifier, "a valid identifier to denote the name of the label that this break statement should break to")
		}

		lmkParser.parseEndOfStatement()
	case TokenContinue:
		lmkParser.eat(TokenContinue, "the 'continue' keyword to start a continue statement")
		ast = InitAST(AST_Directive, context, parent, token.Line, token.Column)
		directive := ast.AsDirective()
		directive.Type = ASTDirective_Continue

		token = lmkParser.next()

		if token.TokenType == TokenIdentifier {
			identifier := InitAST(AST_Identifier, context, parent, token.Line, token.Column)
			rawId := identifier.AsIdentifier()
			identifier.Id = token.Value
			directive.Arg1 = identifier

			enclosingLoop := parent.FindParent(func(la *LmkAst) bool {
				isLoop := la.isOfType(AST_While) || la.isOfType(AST_Forever)
				return isLoop && la.AsConditional().Label == identifier.Id
			})

			if enclosingLoop == nil {
				config.PrintCompilerError(lmkParser.File, "Found a continue statement with a label, but there are no enclosing loops to continue to.", int(token.Line), int(token.Column))
			}

			rawId.Tagged = enclosingLoop
			lmkParser.eat(TokenIdentifier, "a valid identifier to denote the name of the label that this continue statement should continue to")
		}

		lmkParser.parseEndOfStatement()
	case TokenDefer:
		lmkParser.eat(TokenDefer, "the 'defer' keyword to start a defer statement")
		ast = InitAST(AST_Directive, context, parent, token.Line, token.Column)
		directive := ast.AsDirective()
		directive.Type = ASTDirective_Defer
		directive.Arg1 = lmkParser.parseExpression(parent, context)
		lmkParser.parseEndOfStatement()
	default:
		ast = lmkParser.parseExpression(parent, context)
		lmkParser.parseEndOfStatement()
	}

	return ast
}

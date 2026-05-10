package parser

import (
	"fmt"
	"lmc/config"
)

func (parser *LmkParser) parseStatementInFunction(parent *LmkAst, context *LmkAst, scope int) *LmkAst {
	token := parser.next()
	var ast *LmkAst = nil

	//? If this is an if statement...
	switch token.TokenType {
	case TokenIf:
		// First, eat the `if` token.
		parser.eat(TokenIf, "the 'if' keyword to start an if expression")

		// Next, create the 'if' AST.
		ast = InitAST(AST_If, context, parent, token.Line, token.Column)
		control := ast.AsConditional()

		//? If this failed.
		if control == nil {
			config.PrintCompilerError(parser.File, "Failed to create the if statement.", int(token.Line), int(token.Column))
			return nil
		}

		control.Condition = parser.parseExpression(parent, context)
		token = parser.next()

		switch token.TokenType {
		case TokenSemicolon:
			parser.eat(TokenSemicolon, "a semicolon to close the body of the if expression")
		case TokenLBrace:
			control.Children = parser.parseBlock(ast, context, TokenFunction)
		default:
			control.Children = InitBlock()
			control.Children.AddChild(parser.parseStatementInFunction(ast, context, TokenFunction))
		}

		//? If there is an else statement...
		token = parser.next()

		if token.TokenType == TokenElse {
			// Eat the else token.
			parser.eat(TokenElse, "the 'else' keyword to start the else branch of this if expression")

			elseBranch := InitAST(AST_Else, context, parent, token.Line, token.Column)
			elseControl := elseBranch.AsConditional()

			//? If this failed.
			if elseBranch == nil {
				config.PrintCompilerError(parser.File, "Failed to create the else branch of this if statement.", int(token.Line), int(token.Column))
				return nil
			}

			token = parser.next()

			switch token.TokenType {
			case TokenSemicolon:
				parser.eat(TokenSemicolon, "a semicolon to close the body of the else expression")
			case TokenLBrace:
				elseControl.Children = parser.parseBlock(elseBranch, context, TokenFunction)
			default:
				elseControl.Children = InitBlock()
				elseControl.Children.AddChild(parser.parseStatementInFunction(elseBranch, context, TokenFunction))
			}
		}
	case TokenWhen:
		parser.eat(TokenWhen, "the 'when' keyword to start a when expression")

		ast = InitAST(AST_When, context, parent, token.Line, token.Column)
		control := ast.AsConditional()

		//? If this failed.
		if control == nil {
			config.PrintCompilerError(parser.File, "Failed to create the when statement.", int(token.Line), int(token.Column))
			return nil
		}

		control.Condition = parser.parseExpression(parent, context)

		token = parser.next()

		switch token.TokenType {
		case TokenSemicolon:
			parser.eat(TokenSemicolon, "a semicolon to close the body of the when expression")
		case TokenLBrace:
			control.Children = parser.parseBlock(ast, context, TokenFunction)
		default:
			control.Children = InitBlock()
			control.Children.AddChild(parser.parseStatementInFunction(ast, context, TokenFunction))
		}
	case TokenWhile:
		parser.eat(TokenWhile, "the 'while' keyword to start a while loop")

		ast = InitAST(AST_While, context, parent, token.Line, token.Column)
		control := ast.AsConditional()

		//? If this failed.
		if control == nil {
			config.PrintCompilerError(parser.File, "Failed to create the while statement.", int(token.Line), int(token.Column))
			return nil
		}

		control.Condition = parser.parseExpression(parent, context)

		token = parser.next()

		switch token.TokenType {
		case TokenSemicolon:
			parser.eat(TokenSemicolon, "a semicolon to close the body of the while loop")
		case TokenLBrace:
			control.Children = parser.parseBlock(ast, context, TokenFunction)
		default:
			control.Children = InitBlock()
			control.Children.AddChild(parser.parseStatementInFunction(ast, context, TokenFunction))
		}

	case TokenMatch:
		parser.eat(TokenMatch, "the 'match' keyword to start a match expression")
		ast = InitAST(AST_MatchBlock, context, parent, token.Line, token.Column)
		match := ast.AsMatchBlock()

		//? Move forward and parse the conditional.
		match.Conditional = parser.parseExpression(parent, context)
		match.IsExpression = false

		//? Move forward and parse the branches.
		parser.eat(TokenLBrace, "the opening brace '{' to denote the start of the match branches")
		token = parser.next()

		//? Continue until we reach the end.
		for token.TokenType != TokenRBrace {
			branchTag := parser.parseIdentifierExpression(parent, context)
			token = parser.next()
			branch := parser.parseBlock(ast, context, TokenFunction)

			match.Entries[branchTag] = branch
			token = parser.next()

			if token.TokenType != TokenRBrace {
				parser.eat(TokenComma, "a comma ',' to separate the branches of this match expression")
			}

			token = parser.next()
		}

		parser.eat(TokenRBrace, "the closing brace '}' to denote the end of the match branches")

	case TokenForever:
		parser.eat(TokenForever, "the 'forever' keyword to start a forever loop")

		ast = InitAST(AST_Forever, context, parent, token.Line, token.Column)
		control := ast.AsConditional()

		//? If this failed.
		if control == nil {
			config.PrintCompilerError(parser.File, "Failed to create the forever statement.", int(token.Line), int(token.Column))
			return nil
		}

		token = parser.next()

		switch token.TokenType {
		case TokenSemicolon:
			parser.eat(TokenSemicolon, "a semicolon to close the body of the forever loop")
		case TokenLBrace:
			control.Children = parser.parseBlock(ast, context, TokenFunction)
		default:
			control.Children = InitBlock()
			control.Children.AddChild(parser.parseStatementInFunction(ast, context, TokenFunction))
		}
	case TokenColon:
		parser.eat(TokenColon, "a colon to start a label declaration")
		identifierToken := parser.eat(TokenIdentifier, "a valid identifier to denote the name of this label")
		parser.eat(TokenAssignEqual, "an equal sign to signify the declaration of this label")

		ast = parser.parseStatementInFunction(parent, context, scope)
		conditional := ast.AsConditional()
		conditional.Label = identifierToken.Value
	case TokenLet:
		ast = parser.parseVariableDeclaration(parent, context)
		ast.Scope |= ASTScope_Local
	case TokenReturn:
		parser.eat(TokenReturn, "the 'return' keyword to start a return statement")
		ast = InitAST(AST_Directive, context, parent, token.Line, token.Column)
		directive := ast.AsDirective()

		returnValue := parser.parseComplexExpression(parent, context)
		directive.Type = ASTDirective_Return
		directive.Arg1 = returnValue
		parser.parseEndOfStatement()
	case TokenBreak:
		parser.eat(TokenBreak, "the 'break' keyword to start a break statement")
		ast = InitAST(AST_Directive, context, parent, token.Line, token.Column)
		directive := ast.AsDirective()
		directive.Type = ASTDirective_Break
		token = parser.next()

		if token.TokenType == TokenIdentifier {
			identifier := InitAST(AST_Identifier, context, parent, token.Line, token.Column)
			rawId := identifier.AsIdentifier()
			identifier.Id = token.Value
			directive.Arg1 = identifier

			enclosingLoop := parent.FindParent(func(la *LmkAst) bool {
				isLoop := la.IsOfType(AST_While) || la.IsOfType(AST_Forever)
				return isLoop && la.AsConditional().Label == identifier.Id
			})

			if enclosingLoop == nil {
				config.PrintCompilerError(parser.File, "Found a break statement with a label, but there are no enclosing loops to break out of.", int(token.Line), int(token.Column))
			}

			rawId.Tagged = enclosingLoop
			parser.eat(TokenIdentifier, "a valid identifier to denote the name of the label that this break statement should break to")
		}

		parser.parseEndOfStatement()
	case TokenContinue:
		parser.eat(TokenContinue, "the 'continue' keyword to start a continue statement")
		ast = InitAST(AST_Directive, context, parent, token.Line, token.Column)
		directive := ast.AsDirective()
		directive.Type = ASTDirective_Continue

		token = parser.next()

		if token.TokenType == TokenIdentifier {
			identifier := InitAST(AST_Identifier, context, parent, token.Line, token.Column)
			rawId := identifier.AsIdentifier()
			identifier.Id = token.Value
			directive.Arg1 = identifier

			enclosingLoop := parent.FindParent(func(la *LmkAst) bool {
				isLoop := la.IsOfType(AST_While) || la.IsOfType(AST_Forever)
				return isLoop && la.AsConditional().Label == identifier.Id
			})

			if enclosingLoop == nil {
				config.PrintCompilerError(parser.File, "Found a continue statement with a label, but there are no enclosing loops to continue to.", int(token.Line), int(token.Column))
			}

			rawId.Tagged = enclosingLoop
			parser.eat(TokenIdentifier, "a valid identifier to denote the name of the label that this continue statement should continue to")
		}

		parser.parseEndOfStatement()
	case TokenDefer:
		parser.eat(TokenDefer, "the 'defer' keyword to start a defer statement")
		ast = InitAST(AST_Directive, context, parent, token.Line, token.Column)
		directive := ast.AsDirective()
		directive.Type = ASTDirective_Defer
		directive.Arg1 = parser.parseComplexExpression(parent, context)
		parser.parseEndOfStatement()
	default:
		ast = parser.parseStatement(parent, context)
	}

	return ast
}

func (parser *LmkParser) parseBlock(parent *LmkAst, context *LmkAst, entityType LmkTokenType) *LmkBlock {
	block := InitBlock()
	parser.eat(TokenLBrace, "a left curly brace '{' to mark the start of the body of this class")

	// Look ahead a little.
	token := parser.next()

	// If this is a class, we look out for constructors, function definitions, field definitions, and so on.
	for token.TokenType != TokenRBrace {
		var ast *LmkAst = nil

		//? Parse the thing we are focusing on here.
		switch entityType {
		case TokenEnum:
			ast = parser.parseEnumBody(parent, context, 0)
		case TokenBase:
			ast = parser.parseBaseBody(parent, context, 0)
		case TokenClass:
			ast = parser.parseClassBody(parent, context, 0)
		default:
			ast = parser.parseStatementInFunction(parent, context, 0)
		}

		//? If this is not defined.
		if ast == nil {
			config.PrintCompilerError(parser.File, "Invalid entity type for block parsing", int(token.Line), int(token.Column))
		}

		//? Append like so.
		block.AddChild(ast)

		// Compare what we are looking for in this entity type to what we are seeing here.
		token = parser.next()
	}

	// Now, eat the closing brace.
	parser.eat(TokenRBrace, "a right curly brace '}' to mark the end of the body of this class declaration")

	// Return the block
	return block
}

func (parser *LmkParser) parseVariableDeclaration(parent *LmkAst, context *LmkAst) *LmkAst {
	parser.eat(TokenLet, "the 'let' keyword to declare a variable")

	token := parser.next()
	ast := InitAST(AST_VariableDeclaration, context, parent, token.Line, token.Column)
	variable := ast.AsVariable()

	if token.TokenType == TokenMutable {
		parser.eat(TokenMutable, "ERROR in lmkParser.parseVariableDeclaration")
		ast.Flags |= ASTFlag_Mutable
		token = parser.next()
	}

	token = parser.eat(TokenIdentifier, "the identifier of this variable")
	ast.Id = token.Value
	ast.setAlias(parent)

	if !IsLegalIdentifier(ast.Id) {
		if context.Alias != ast.GetExpectedLocation() {
			config.PrintCompilerError(parser.File, fmt.Sprintf("Illegal identifier. The identifier '%s' is reserved for use in '%s' but found '%s'. This distribution of the Landmark development environment does not follow the required standards.", token.Value, ast.GetExpectedLocation(), context.Alias), int(token.Line), int(token.Column))
		}

		// This class is now a native class.
		ast.Flags |= ASTFlag_Native
	}

	token = parser.next()

	if token.TokenType == TokenColon {
		parser.eat(TokenColon, "a colon ':' to separate the identifier of this variable from its type")
		variable.DataType = parser.parseTypeIdentifier(parent, context)
		token = parser.next()
	}

	if token.TokenType == TokenAssignEqual {
		parser.eat(TokenAssignEqual, "an equal sign '=' to separate the identifier of this variable from its initializer")
		variable.InitialValue = parser.parseComplexExpression(ast, context)
		token = parser.next()
	}

	if variable.DataType == nil && variable.InitialValue == nil {
		config.PrintCompilerError(parser.File, "A variable declaration must have either a type annotation or an initializer.", int(token.Line), int(token.Column))
	}

	parser.parseEndOfStatement()
	return ast
}

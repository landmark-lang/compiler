package parser

import (
	"fmt"
	"lmc/config"
)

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
	lmkParser.eat(TokenLet, "the 'let' keyword to declare a variable")

	token := lmkParser.next()
	ast := InitAST(AST_VariableDeclaration, context, parent, token.Line, token.Column)
	variable := ast.AsVariable()

	if token.TokenType == TokenMutable {
		lmkParser.eat(TokenMutable, "ERROR in lmkParser.parseVariableDeclaration")
		ast.Flags |= ASTFlag_Mutable
		token = lmkParser.next()
	}

	token = lmkParser.eat(TokenIdentifier, "the identifier of this variable")
	ast.Id = token.Value
	ast.setAlias(parent)

	if !IsLegalIdentifier(ast.Id) {
		if context.Alias != ast.GetExpectedLocation() {
			config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Illegal identifier. The identifier '%s' is reserved for use in '%s' but found '%s'. This distribution of the Landmark development environment does not follow the required standards.", token.Value, ast.GetExpectedLocation(), context.Alias), int(token.Line), int(token.Column))
		}

		// This class is now a native class.
		ast.Flags |= ASTFlag_Native
	}

	token = lmkParser.next()

	if token.TokenType == TokenColon {
		lmkParser.eat(TokenColon, "a colon ':' to separate the identifier of this variable from its type")
		variable.DataType = lmkParser.parseTypeIdentifier(parent, context)
		token = lmkParser.next()
	}

	if token.TokenType == TokenAssignEqual {
		lmkParser.eat(TokenAssignEqual, "an equal sign '=' to separate the identifier of this variable from its initializer")
		variable.InitialValue = lmkParser.parseExpression(ast, context)
		token = lmkParser.next()
	}

	if variable.DataType == nil && variable.InitialValue == nil {
		config.PrintCompilerError(lmkParser.File, "A variable declaration must have either a type annotation or an initializer.", int(token.Line), int(token.Column))
	}

	lmkParser.parseEndOfStatement()
	return ast
}

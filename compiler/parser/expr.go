package parser

import (
	"fmt"
	"lmc/config"
)

func createPropertyReference() *LmkPropertyReference {
	value := new(LmkPropertyReference)
	value.Value = nil
	return value
}

func (lmkParser *LmkParser) parseSingleIdentifier(parent *LmkAst, context *LmkAst) *LmkAst {
	// We should have our identifier.
	token := lmkParser.next()

	//? If this is not a valid identification type...
	if !token.IsIdentifier() {
		lmkParser.eat(token.TokenType, "a valid identifier")
	}

	lmkParser.eat(token.TokenType, "a valid identifier")
	ast := InitAST(AST_Identifier, context, parent, token.Line, token.Column)
	ast.Id = token.Value
	ast.setAlias(parent) // TODO: Wait to see if this is actually okay.

	// Now, we begin to parse each one.
	return ast
}

func (lmkParser *LmkParser) parseSimpleLiteral(parent *LmkAst, context *LmkAst) *LmkAst {
	token := lmkParser.next()

	var ast *LmkAst = nil

	switch token.TokenType {
	case TokenLiteralInt:
		ast = InitAST(AST_IntLiteral, context, parent, token.Line, token.Column)
		ast.Value = token.Value
	case TokenLiteralFloat:
		ast = InitAST(AST_FloatLiteral, context, parent, token.Line, token.Column)
		ast.Value = token.Value
	case TokenLiteralString:
		ast = InitAST(AST_StringLiteral, context, parent, token.Line, token.Column)
		ast.Value = token.Value
	case TokenLiteralCharacter:
		ast = InitAST(AST_CharacterLiteral, context, parent, token.Line, token.Column)
		ast.Value = token.Value
	case TokenLiteralBoolean:
		ast = InitAST(AST_BooleanLiteral, context, parent, token.Line, token.Column)
		ast.Value = token.Value
	case TokenLiteralNull:
		ast = InitAST(AST_NullLiteral, context, parent, token.Line, token.Column)
		ast.Value = nil
	case TokenLiteralContext:
		ast = InitAST(AST_ContextLiteral, context, parent, token.Line, token.Column)
		ast.Value = token.Value
	default:
		config.PrintCompilerError(lmkParser.File, "Expected a literal value.", int(token.Line), int(token.Column))
	}

	lmkParser.eat(token.TokenType, "???")

	return ast
}

func (lmkParser *LmkParser) parseExpressionUnit(parent *LmkAst, context *LmkAst) *LmkAst {
	token := lmkParser.next()

	//? Only log this in debug mode.
	if config.PanicOnError == "true" {
		fmt.Printf("Parsing expression unit '%s'\n", token.String())
	}

	var ast *LmkAst = nil

	if token.TokenType == TokenLParen {
		lmkParser.eat(TokenLParen, "the opening parenthesis of a grouping expression")
		ast = lmkParser.parseExpression(parent, context)
		lmkParser.eat(TokenRParen, "the closing parenthesis of a grouping expression")
	} else if token.IsLiteral() {
		ast = lmkParser.parseSimpleLiteral(parent, context)
	} else if token.TokenType == TokenLBracket {
		ast = lmkParser.parseArrayLiteral(parent, context)
	} else {
		ast = lmkParser.parseIdentifierExpression(parent, context)
	}

	return ast
}

func (lmkParser *LmkParser) parseExpressionWith(parent, context *LmkAst, bp LmkBindingPower) *LmkAst {
	token := lmkParser.next()
	nudHandler, exists := nudLookupTable[token.TokenType]

	var left *LmkAst = nil

	if !exists {
		left = lmkParser.parseExpressionUnit(parent, context)
	} else {
		left = nudHandler(parent, context)
	}

	for bpLookupTable[lmkParser.next().TokenType] > bp {
		token = lmkParser.next()
		ledHandler, exists := ledLookupTable[token.TokenType]

		if !exists {
			panic(fmt.Sprintf("LED Handler expected for token %s\n", token.String()))
		}

		left = ledHandler(parent, context, left, bp)
	}

	return left
}

func (lmkParser *LmkParser) parseExpression(parent *LmkAst, context *LmkAst) *LmkAst {
	return lmkParser.parseExpressionWith(parent, context, BindingPowerNone)
}

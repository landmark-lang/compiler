#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

LmkAst* lmk_parser_parseObjectReference(LmkParser* this, LmkAst* context, LmkAst* lhs) {
	LmkToken* token = lmk_parser_peek(this, 0);

	//? If this is not an object reference... you can go back now.
	if(is_undefined(lhs) || token->type != TokenDotClass) {
		return lhs;
	}

	// For now just return null
	return null;
}

LmkAst* lmk_parser_parseExpressionUnit(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = null;

	if(token->type == TokenLiteralBoolean) {
		// First, eat the boolean literal.
		lmk_parser_eat(this, TokenLiteralBoolean, "a boolean literal. Internal error at " __FILE__);

		// Move along.
		ast = lmk_ast_init(AST_BooleanLiteral, context, token->line, token->column, context->source);
		LmkVariable* var = ast->value.asValue;

		// The alias of this literal is its value.
		ast->alias = token->value;

		// Assign the properties of the value type.
		var->type = ValueType_Concrete;
		var->typeClass = lmk_parser_getClassDeclaration(this, context, str_clone("boolean"));
		var->typename = var->typeClass->alias;
	}

	else if(token->type == TokenLiteralInt) {
		// First, eat the boolean literal.
		lmk_parser_eat(this, TokenLiteralInt, "an integer literal. Internal error at " __FILE__);

		// Move along.
		ast = lmk_ast_init(AST_IntLiteral, context, token->line, token->column, context->source);
		LmkVariable* var = ast->value.asValue;

		// The alias of this literal is its value.
		ast->alias = token->value;

		// Assign the properties of the value type.
		var->type = ValueType_Concrete;
		var->typeClass = lmk_parser_getClassDeclaration(this, context, str_clone("int"));
		var->typename = var->typeClass->alias;
	}

	// Return this but parse all the object references associated with it.
	return lmk_parser_parseObjectReference(this, context, ast);
}
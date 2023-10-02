#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

LmkAst* lmk_parser_parseFunctionDeclaration(LmkParser* this, LmkAst* context) {
	int flags = 0;
	LmkToken* token = lmk_parser_peek(this, 0); //  Look ahead

	// If this is the native keyword
	if(token->type == TokenNative) {
		lmk_parser_eat(this, TokenNative, "the '__lmk_native' token while parsing a function declaration.");
		token = lmk_parser_peek(this, 0);
	}

	// This is the first one.
	if(token->type == TokenAsync) {
		lmk_parser_eat(this, TokenAsync, "the 'async' keyword while parsing a function declaration");
		token = lmk_parser_peek(this, 0);

		// Let's check out what comes next.
		if(token->type == TokenMultiply) {
			lmk_parser_eat(this, TokenMultiply, "the '*' token while parsing an async function declaration.");
			flags |= ASTFlag_AsyncVoid;
		}

		else if(token->type == TokenPow) {
			lmk_parser_eat(this, TokenMultiply, "the '**' token while parsing an async function declaration.");
			flags |= ASTFlag_AsyncStream;
		}

		else {
			flags |= ASTFlag_Async;
		}
	}

	// Let's eat the function keyword next.
	lmk_parser_eat(this, TokenFunction, "the 'fn' keyword to start the declaration of a function");

	// Eat the identifier.
	token = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of the function being declared.");

	// Create the AST of this function.
	LmkAst* ast = lmk_ast_init(AST_FunctionDeclaration, context, token->line, token->column, context->source);
	ast->flags |= flags;
	ast->value.asFunction->tag = lmk_str_cloneString(token->value); // The ID of this function is its tag.

	// Look ahead to check out what is next.
	token = lmk_parser_peek(this, 0);

	//? If this is a lesser than symbol (meaning this is a generic function.)
	if(token->type == TokenLesser) {
		ast->value.asFunction->template = lmk_parser_parseTemplateDeclaration(this, context);
		token = lmk_parser_peek(this, 0);
	}

	//? After this, move forward.
	// TODO: Parse the parameters of the function.

	// Return this.
	return ast;
}

LmkAst* lmk_parser_parseFunctionalType(LmkParser* this, LmkAst* context) {
	return null;
}

LmkAst* lmk_parser_parseStatementInFunction(LmkParser* this, LmkAst* context) {
	return null;
}

LmkAst* lmk_parser_parseFunctionAsValue(LmkParser* this, LmkAst* context) {
	return null;
}
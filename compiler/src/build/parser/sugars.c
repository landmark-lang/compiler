#include <lmc/parser.h>
#include <lmk/console.h>

LmkAst* lmk_parser_parseSubscriptOperator(LmkParser* this, LmkAst* context, LmkAst* lhs) {
	LmkToken* token = lmk_parser_peek(this, 0);

	// This is funny...
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionCall);
	ast->line = token->line;
	ast->column = token->column;
	ast->id = str_clone("$subscriptOperator");
	ast->lhs = lmk_ast_init(LmkAstType_Parametric);
	ast->lhs->line = token->line;
	ast->lhs->column = token->column;
	ast->lhs->mutable = false;
	ast->lhs->id = str_clone("$functionArgs");
	ast->lhs->context = ast;
	ast->lhs->children = lmk_vec_init(Pointer);
	ast->lhs->children->mutable = true;

	// Return the abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_parseSubscriptOperator(LmkParser* this, LmkAst* context, LmkAst* lhs) {
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this is not a left bracket...
	if(token->type != TokenLBracket) {
		return lhs; // Just return the left hand side.
	}

	// Eat the left bracket..
	lmk_parser_eat(this, TokenLBracket, "an opening bracket '[' to start this subscript operator");

	// If this does not implement IndexedCollection
	if(is_undefined(lmk_parser_classImplements(lhs->typeClass, str_clone("IndexedCollection")))) {
		char buffer[1024];
		snprintf(buffer, 1024, "The type '%s' does not inherit from the base IndexedCollection. This is required before any instance of a class is allowed to use the subscript operator.", lhs->typeClass->alias->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// This is funny...
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionCall);
	ast->line = token->line;
	ast->column = token->column;
	ast->id = str_clone("$subscriptOperator");
	ast->lhs = lmk_ast_init(LmkAstType_Parametric);
	ast->lhs->line = token->line;
	ast->lhs->column = token->column;
	ast->lhs->mutable = false;
	ast->lhs->id = str_clone("$functionArgs");
	ast->lhs->context = ast;
	ast->lhs->children = lmk_vec_init(Pointer);
	ast->lhs->children->mutable = true;

	// This is the right hand side of the expression
	LmkAst* rhs = lmk_parser_parseExpression(this, context);

	// This is fair enough.
	LmkString* indexType = lmk_str_init("get(", true);
	lmk_str_pushString(indexType, rhs->dataType);

	// Push this to the top of that one
	lmk_str_push_char(indexType, ')');

	// Retrieve the invocation function...
	LmkAst* function = lmk_ast_getChildFrom(lhs->typeClass, indexType);

	// This  is a problem
	if(is_undefined(function)) {
		__lmkPrintError(this->file, "Critical error", token->line, token->column, true);
	}

	// Now... we can push the identifier...
	lmk_ast_addChild(ast->lhs, lhs); // This is the this keyword...

	// Now we can push the second parameter.
	lmk_ast_addChild(ast->lhs, rhs); // This is fine.

	// Close the subscript operator...
	lmk_parser_eat(this, TokenRBracket, "an closing bracket ']' to close this subscript operator");

	// Now... it is time to do your work.
	ast->typeClass = rhs->typeClass;
	ast->typeName = rhs->typeName;
	ast->dataType = rhs->dataType;
	ast->rhs = function;

	// Return the abstract syntax tree.
	return ast;
}
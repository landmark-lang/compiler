#include <lmc/parser.h>
#include <lmk/console.h>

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
	ast->lhs->children = lmk_vec_init(TypePointer);
	ast->lhs->children->mutable = true;

	// This is the right hand side of the expression
	LmkAst* rhs = lmk_parser_parseExpression(this, context);

	// Close the subscript operator...
	lmk_parser_eat(this, TokenRBracket, "an closing bracket ']' to close this subscript operator");

	// The new value if this is a setter type expression.
	LmkAst* nValue = null;

	// This is fair enough  for now.
	LmkString* indexType = lmk_str_init(null, true);

	// Let us look at what comes next.
	token = lmk_parser_peek(this, 0);

	// If this is an assignment type operator.
	if(token->type == TokenAssignEqual && lhs->flags & LmkAstFlag_Mutable) {
		// This is fair enough as well.
		lmk_parser_eat(this, TokenAssignEqual, "= operator when parsing a subscript setter operation.");

		// This is fair enough.
		lmk_str_push(indexType, "set(");

		// Now...
		nValue = lmk_parser_parseExpression(this, context);
	}

	else {
		lmk_str_push(indexType, "get(");
	}

	// Push the rest of the method onto there...
	lmk_str_pushString(indexType, rhs->dataType);

	// This is quite ridiculous.
	if(is_not_undefined(nValue)) {
		lmk_str_push(indexType, ", ");
		lmk_str_pushString(indexType, nValue->dataType);
	}

	// Push this to the top of that one
	lmk_str_push_char(indexType, ')');

	// Retrieve the invocation function...
	LmkAst* function = lmk_ast_getChildFrom(lhs->typeClass, indexType);

	// This  is a problem
	if(is_undefined(function)) {
		__lmkPrintError(this->file, "Critical error because the function required does not exist.", token->line, token->column, true);
	}

	// Now... we can push the identifier...
	lmk_ast_addChild(ast->lhs, lmk_parseVariableWithHint(this, token, context, lhs));

	// Now we can push the second parameter.
	lmk_ast_addChild(ast->lhs, rhs); // This is fine.

	// If this was a valid subscript setter expression...
	if(is_not_undefined(nValue)) {
		lmk_str_push(ast->id, "Setter");
		lmk_ast_addChild(ast->lhs, nValue);
	}

	else {
		lmk_str_push(ast->id, "Getter");
	}

	// Now... it is time to do your work.
	ast->typeClass = rhs->typeClass;
	ast->typeName = rhs->typeName;
	ast->dataType = rhs->dataType;
	ast->rhs = function;

	// Return the abstract syntax tree.
	return ast;
}
#include <lmc/emit.h>
#include <lmk/lmia.h>
#include <lmk/console.h>
#include <lmc/build.h>

LmkString* lmk_emitter_emitOperation(LmkEmitter* this, LmkAst* context, LmkAst* ast) {
	LmkAst* previous = this->current;
	LmkString* result = lmk_str_init(null, true);

	// This is fair enough.

	// Reset the values... baby.
	this->current = previous;
	return result;
}

LmkString* lmk_emitter_emitExpression(LmkEmitter* this, LmkAst* context, LmkAst* ast) {
	LmkAst* previous = this->current;
	LmkString* result = lmk_str_init(null, true);

	// This is fair enough.
	if(ast->symbolType == LmkSymbolType_Literal) {

	}

	else if(ast->type == LmkAstType_FunctionCall) {
		
	}

	else if(ast->type == LmkAstType_FunctionDeclaration) {

	}

	else if(ast->type == LmkAstType_Expression) {
		
	}

	else {
		printf("\nWhat is a %d?", ast->type);
	}

	// Reset the values... baby.
	this->current = previous;
	return result;
}

LmkString* lmk_emitter_emitConstantValue(LmkEmitter* this, LmkAst* ast) {
	LmkString* result = lmk_str_init(null, true);
	LmkKeyPair* pair = lmk_table_lookup(__compiler->symbolTable, ast->raw);

	// If we cannot find the type of the variable.
	if(is_undefined(pair)) {
		printf("\n");
		char buffer[512];
		snprintf(buffer, 512, "The type of a constant specified (%s) could not be found in the symbol table. We might need to consider revisiting our symbol table storage logic.", ast->raw->raw);
		__lmkPrintError(this->target->raw, buffer, 1, 1, true);
	}

	// Since we found the type, push its index.
	lmk_str_pushInt32(result, pair->index);

	// Fair enough.
	return result;
}

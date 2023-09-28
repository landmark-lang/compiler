#include <lmc/emit.h>
#include <lmk/lmia.h>
#include <lmk/console.h>
#include <lmc/build.h>

LmkString* lmk_emitter_emitAttributeDeclaration(LmkEmitter* this, LmkAst* ast) {
	LmkAst* previous = this->current;
	LmkString* result = lmk_str_init(null, true);

	// This is fair enough.

	// Reset the values... baby.
	this->current = previous;
	return result;
}

LmkString* lmk_emitter_emitEnumDeclaration(LmkEmitter* this, LmkAst* ast) {
	LmkAst* previous = this->current;
	LmkString* result = lmk_str_init(null, true);

	// This is fair enough.

	// Reset the values... baby.
	this->current = previous;
	return result;
}

LmkString* lmk_emitter_emitVariableDeclaration(LmkEmitter* this, LmkAst* ast) {
	LmkAst* previous = this->current;
	LmkString* result = lmk_str_init(null, true);

	uint32_t flags = 0;

	// Something like this.
	if(ast->scope & LmkAstScope_Classified) {
		flags |= SymbolFlag_Classified;
	}

	if(ast->scope & LmkAstScope_Exclusive) {
		flags |= SymbolFlag_Exclusive;
	}

	if(ast->scope & LmkAstScope_Internal) {
		flags |= SymbolFlag_Internal;
	}

	if(ast->scope & LmkAstScope_Local) {
		flags |= SymbolFlag_Local;
	}

	if(ast->flags & LmkAstFlag_Final) {
		flags |= SymbolFlag_Final;
	}

	if(ast->flags & LmkAstFlag_External) {
		flags |= SymbolFlag_External;
	}

	if(ast->flags & LmkAstFlag_Native) {
		flags |= SymbolFlag_Native;
	}

	if(ast->flags & LmkAstFlag_Locked) {
		flags |= SymbolFlag_Locked;
	}

	if(ast->flags & LmkAstFlag_Static) {
		flags |= SymbolFlag_Static;
	}

	// This is fair.
	lmk_str_push_char(result, OP_startVariable);

	// Next... write all the flags we have managed to come up with.
	lmk_str_pushInt32(result, flags);

	// Next... push the symbol table index of your identifier.
	LmkKeyPair* pair = lmk_table_lookup(__compiler->symbolTable, ast->context->type == LmkAstType_Namespace ? ast->alias : ast->id);

	// If this pair does not exist
	if(is_undefined(pair)) {
		printf("\n");
		char buffer[512];
		snprintf(buffer, 512, "The variable/constant specified (%s) could not be found in the symbol table. We might need to consider revisiting our symbol table storage logic.", ast->context->type == LmkAstType_Namespace ? ast->alias->raw : ast->id->raw);
		__lmkPrintError(this->target->raw, buffer, 1, 1, true);
	}

	// Since we found it... push the index of this key pair.
	lmk_str_pushInt32(result, pair->index);

	// After pushing the ID/Alias of the variable... it is time to push its type forward.
	// If this has a type definition and it is not a functional type....
	if(is_not_undefined(ast->typeClass) && ast->typeClass->type != LmkAstType_FunctionalType) {
		pair = lmk_table_lookup(__compiler->symbolTable, ast->typeClass->alias);

		// If we cannot find the type of the variable.
		if(is_undefined(pair)) {
			printf("\n");
			char buffer[512];
			snprintf(buffer, 512, "The type of a variable/constant specified (%s) could not be found in the symbol table. We might need to consider revisiting our symbol table storage logic.", ast->context->type == LmkAstType_Namespace ? ast->alias->raw : ast->id->raw);
			__lmkPrintError(this->target->raw, buffer, 1, 1, true);
		}

		// Since we found the type, push its index.
		lmk_str_pushInt32(result, pair->index);
	}

	// Now... it is time to go see if we have any value on the right hand side.
	if(is_not_undefined(ast->rhs)) { // If this does have a right hand side value.
		// Keeping that here.
		LmkAst* rhs = ast->rhs;

		// Printf
		if(ast->context->type == LmkAstType_Namespace) {
			lmk_emitter_emitStaticInitialization(this, ast, rhs);
		}

		else {
			LmkString* result = lmk_emitter_emitExpression(this, ast->context, rhs);
		}
	}

	// This is also fair.
	lmk_str_push_char(result, OP_endVariable);

	// Reset the values... baby.
	this->current = previous;
	return result;
}

void lmk_emitter_emitStaticInitialization(LmkEmitter* this, LmkAst* var, LmkAst* ast) {
	LmkString* result = this->staticInitialization;

	if(ast->symbolType == LmkSymbolType_Literal) {
		// Copy the value of this literal into the variable specified by the location specified.
		lmk_str_push_char(result, OP_copyInto);
		lmk_str_pushString(result, lmk_emitter_emitSymbolTableIndex(this, var));
		lmk_str_pushString(result, lmk_emitter_emitConstantValue(this, ast));
	}

	else if(ast->type == LmkAstType_FunctionCall) {
		// First, we save our previous state.
		lmk_str_push_char(result, OP_saveState);

		// Now... we deal with the arguments.
		ast->lhs->children->cursor = 0;
		byte reg = Register_r0; // The first register is r0.

		// Now... eat what comes next.
		while(reg <= Register_r19) {
			// This is fair enough.
			LmkAst* child = lmk_vec_next(ast->lhs->children);

			// If this is undefined, break.
			if(is_undefined(child)) {
				break; // If this is no longer defined... break.
			}

			// This is fair enough.
			LmkString* arg = lmk_emitter_emitOperation(this, var->context, child);
		}

		// Then run it.
		if(ast->flags & LmkAstFlag_Async) {
			lmk_str_push_char(result, OP_run);
		}

		// Then do that.
		else if(ast->flags & LmkAstFlag_AsyncStream) {
			lmk_str_push_char(result, OP_callStream);
		}

		// Then do this.
		else if(ast->flags & LmkAstFlag_AsyncVoid) {
			lmk_str_push_char(result, OP_callVoid);
		}

		// Then invoke the function.
		else {
			lmk_str_push_char(result, OP_call);
		}

		// Then push the symbol table index.
		lmk_str_pushString(result, lmk_emitter_emitSymbolTableIndex(this, ast));
	}

	else if(ast->type == LmkAstType_FunctionDeclaration) {
		lmk_str_push_char(result, OP_moveInto);
		lmk_str_pushString(result, lmk_emitter_emitSymbolTableIndex(this, var));
		lmk_str_pushString(result, lmk_emitter_emitSymbolTableIndex(this, ast));
	}

	else if(ast->type == LmkAstType_Expression) {
		
	}

	else {
		printf("\n");
		char buffer[512];
		snprintf(buffer, 512, "The AST-type %d cannot exist at the namespace level. If you wish to use this to initialize a global variable, you must initialize inside of a helper function that would exist somewhere in our pipeline.", ast->type);
		__lmkPrintError(var->context->alias->raw, buffer, ast->line, ast->column, true);
	}
}

LmkString* lmk_emitter_emitSymbolTableIndex(LmkEmitter* this, LmkAst* ast) {
	LmkString* result = lmk_str_init(null, true);

	// Next... push the symbol table index of your identifier.
	LmkKeyPair* pair = lmk_table_lookup(__compiler->symbolTable, ast->alias);

	// If this pair does not exist
	if(is_undefined(pair)) {
		printf("\n");
		char buffer[512];
		snprintf(buffer, 512, "The function specified (%s) could not be found in the symbol table. We might need to consider revisiting our symbol table storage logic.", ast->alias->raw);
		__lmkPrintError(this->target->raw, buffer, 1, 1, true);
	}

	// Since we found it... push the index of this key pair.
	lmk_str_pushInt32(result, pair->index);

	// Fair enough.
	return result;
}
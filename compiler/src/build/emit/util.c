#include <lmc/emit.h>
#include <lmk/lmia.h>
#include <lmk/alloc_tracker.h>
#include <lmc/build.h>
#include <lmk/console.h>

LmkEmitter* lmk_emitter_init() {
	LmkEmitter* emitter = lmk_alloc_alloc(__arena, sizeof(LmkEmitter));
	emitter->correction = 0;
	emitter->corrections = null;
	emitter->current = null;
	emitter->emitted = lmk_table_init(1024 * 1024, TypePointer);
	emitter->target = null;
	emitter->staticInitialization = lmk_str_init(null, true);
	return emitter;
}

LmkString* lmk_emitter_emitNamespace(LmkEmitter* this, LmkAst* namespace) {
	LmkAst* previous = this->current;
	LmkString* result = lmk_str_init(null, true);
	lmk_str_push_char(result, OP_startNamespace); // First thing that goes here is the namespace start delimiter.

	// Err... now... we have an issue.
	LmkKeyPair* pair = lmk_table_lookup(__compiler->symbolTable, namespace->alias);

	// If this pair does not exist
	if(is_undefined(pair)) {
		printf("\n");
		char buffer[512];
		snprintf(buffer, 512, "The namespace specified (%s) could not be found in the symbol table. We might need to consider revisiting our symbol table storage logic.", namespace->alias->raw);
		__lmkPrintError(this->target->raw, buffer, 1, 1, true);
	}

	// After that... we push the index of this namespace in the symbol table to the result
	lmk_str_pushInt32(result, pair->index);

	// Up next... for each symbol in the namespace... we emit the bytecode for it.
	namespace->children->cursor = 0; // Return the cursor to the beginning.
	for(LmkAst* child = lmk_vec_next(namespace->children); is_not_undefined(child); child = lmk_vec_next(namespace->children)) {
		lmk_str_pushString(result, lmk_emitter_emitSyntaxTree(this, child));
	}

	// Reset the AST in focus to what it previously was.
	this->current = previous;
	lmk_str_push_char(result, OP_endNamespace); //Last thing is the namespace finish delimiter.
	return result;
}

LmkString* lmk_emitter_emitSyntaxTree(LmkEmitter* this, LmkAst* ast) {
	LmkAst* previous = this->current;
	LmkString* result = null;

	// This pair in case it has been emitted already.
	LmkKeyPair* pair = lmk_table_lookup(this->emitted, ast->alias);

	// This is weird.
	if(is_not_undefined(ast->alias) && is_not_undefined(pair)) {
		printf("Possible duplicate of %s!\n", pair->key->raw);
		return null;
	}

	// This is fair enough.
	switch(ast->type) {
		case LmkAstType_AttributeDefinition: {
			result = lmk_emitter_emitAttributeDeclaration(this, ast);
		}	break;

		case LmkAstType_BaseDefinition: {
			result = lmk_emitter_emitBaseDeclaration(this, ast);
		}	break;

		case LmkAstType_ClassDefinition: {
			result = lmk_emitter_emitClassDeclaration(this, ast);
		}	break;

		case LmkAstType_EnumDeclaration: {
			result = lmk_emitter_emitEnumDeclaration(this, ast);
		}	break;

		case LmkAstType_FunctionDeclaration: {
			result = lmk_emitter_emitFunctionDeclaration(this, ast);
		}	break;

		case LmkAstType_VariableDeclaration: {
			result = lmk_emitter_emitVariableDeclaration(this, ast);
		}	break;

		default: {
			printf("The type was %d\n", ast->type);
			__lmkPrintError(ast->id->raw, "Unexpected AST type", ast->line, ast->column, true);
			exit(11);
		}	break;
	}

	// Reset the values... baby.
	this->current = previous;
	return result;
}
#include <lmc/emit.h>
#include <lmk/lmia.h>
#include <lmc/build.h>
#include <lmk/console.h>

LmkString* lmk_emitter_emitFunctionDeclaration(LmkEmitter* this, LmkAst* ast) {
	if(ast->unsatisfiedTemplates) {
		return null;
	}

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

	if(ast->flags & LmkAstFlag_External) {
		flags |= SymbolFlag_External;
	}

	if(ast->flags & LmkAstFlag_Native) {
		flags |= SymbolFlag_Native;
	}

	if(ast->flags & LmkAstFlag_Static) {
		flags |= SymbolFlag_Static;
	}

	// Next... write all the flags we have managed to come up with.
	lmk_str_pushInt32(result, flags);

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

	// Reset the values... baby.
	this->current = previous;
	return result;
}
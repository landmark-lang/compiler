#include <lmc/emit.h>
#include <lmk/lmia.h>
#include <lmc/build.h>

LmkString* lmk_emitter_emitFunctionDeclaration(LmkEmitter* this, LmkAst* ast) {
	LmkAst* previous = this->current;
	LmkString* result = lmk_str_init(null, true);

	// This is fair enough.

	// Reset the values... baby.
	this->current = previous;
	return result;
}
#include <lmc/emit.h>
#include <lmk/lmia.h>
#include <lmc/build.h>

LmkString* lmk_emitter_emitSymbolTable(LmkEmitter* this) {
	LmkString* value = lmk_str_init(null, true);
	LmkHashTable* table = __compiler->symbolTable;
	lmk_str_push_char(value, OP_startSymbolTable);
	Vec(LmkKeyPair*)* values = lmk_vec_init_sized(TypePointer, __compiler->symbolTable->length);

	// First... keep we need to sort every symbol in the symbol table.
	for(int i = 0; i < table->size; i++) {
		// The current child in focus.
		LmkKeyPair* child = table->entries[i];

		// If this child is not undefined.
		while(is_not_undefined(child)) {
			// Just print the index of this guy for now.
			values->raw[child->index] = child; // Lock this in position.

			// Move forward.
			child = child->next;
		}
	}

	// After sorting the symbols... now we need to emit them in order.
	for(int i = 0; i < values->size; i++) {
		LmkKeyPair* pair = lmk_vec_itemAt(values, i);
		lmk_str_push_char(value, pair->type); // This is fair.

		// If this is a string...
		if(pair->type == TypeString) {
			// First, push the length of the string... then push the string.
			lmk_str_pushInt64(value, pair->key->length);
			lmk_str_pushString(value, pair->key); // Then push the string itself.
		}

		else if(pair->type == TypeFloat || pair->type == TypeInt) {
			lmk_str_pushInt64(value, pair->value.as_int);
		}

		// If this is not something we expect to see... abort the mission because this is not our expected result.
		else {
			printf("The type is %d\n", pair->type);
			exit(11);
		}
	}

	// Now, for the end of the symbol table.
	lmk_str_push_char(value, OP_endSymbolTable);
	return value;
}
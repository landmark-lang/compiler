#include <lmc/emit.h>

static inline void lmk_emit_objectClass(LmkASTOptimizer* this, LmkAstContext* class, LmkEmissionPair pair) {
	LmkString* header = pair.header;
	LmkString* content = pair.content;

	//* First, emit the forward declaration in the headers.
	lmk_str_push(header, "struct ");
	lmk_str_pushString(header, lmk_emit_getIdentifier(class->raw));
	lmk_str_push(header, ";\n");

}

LmkEmissionPair lmk_emit_class(LmkASTOptimizer* this, LmkAstContext* class) {
	LmkString* header = lmk_str_init(null, true);
	LmkString* content = lmk_str_init(null, true);

	// First, get the raw class.
	LmkAst* rawClass = class->raw;

	//? For the any class....
	if(str_equals(rawClass->id, "any")) {
		lmk_str_push(header, "typedef void* ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the boolean class.
	else if(str_equals(rawClass->id, "boolean")) {
		lmk_str_push(header, "typedef uint8_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the byte class.
	else if(str_equals(rawClass->id, "byte")) {
		lmk_str_push(header, "typedef uint8_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the char class.
	else if(str_equals(rawClass->id, "char")) {
		lmk_str_push(header, "typedef uint32_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the 16-bit integer class.
	else if(str_equals(rawClass->id, "int16")) {
		lmk_str_push(header, "typedef int16_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the unsigned 16-bit integer class.
	else if(str_equals(rawClass->id, "uint16")) {
		lmk_str_push(header, "typedef uint16_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the 32-bit integer class.
	else if(str_equals(rawClass->id, "int32")) {
		lmk_str_push(header, "typedef int32_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the unsigned 32-bit integer class.
	else if(str_equals(rawClass->id, "uint32")) {
		lmk_str_push(header, "typedef uint32_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the 64-bit integer class.
	else if(str_equals(rawClass->id, "int64")) {
		lmk_str_push(header, "typedef int64_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the unsigned 64-bit class.
	else if(str_equals(rawClass->id, "uint64")) {
		lmk_str_push(header, "typedef uint64_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the 128-bit integer class.
	else if(str_equals(rawClass->id, "int128")) {
		lmk_str_push(header, "typedef __int128_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the unsigned 128-bit class.
	else if(str_equals(rawClass->id, "uint128")) {
		lmk_str_push(header, "typedef __uint128_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the 32-bit floating point numbers
	else if(str_equals(rawClass->id, "float32")) {
		lmk_str_push(header, "typedef float ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the 64-bit floating point numbers
	else if(str_equals(rawClass->id, "float64")) {
		lmk_str_push(header, "typedef double ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the 128-bit floating point numbers
	else if(str_equals(rawClass->id, "float128")) {
		lmk_str_push(header, "typedef __float128 ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the function types.
	else if(str_equals(rawClass->id, "fn")) {
		lmk_str_push(header, "typedef void ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? If this is nothing that we need to take extra caution about...
	else {
		lmk_emit_objectClass(this, class, (LmkEmissionPair) {
			.filename = null,
			.header = header,
			.content = content
		});
	}

	// Return the emission pair.
	return (LmkEmissionPair) {
		.filename = null,
		.header = header,
		.content = content
	};
}

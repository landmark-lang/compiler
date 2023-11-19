#include <lmc/emit.h>

static inline void lmk_emit_enumVariant(LmkASTOptimizer* this, LmkAstContext* enumeration, LmkEmissionPair pair) {
	LmkString* header = pair.header;
	LmkString* extra = pair.filename;

	// For the declaration of it in advance.
	LmkString* value = lmk_str_init(null, true);
	lmk_str_pushString(value, lmk_emit_typeIdentifier(enumeration->raw, false));
	lmk_str_push(value, ";\n");

	// For the declaration of this tuple...
	LmkString* body = lmk_str_init(null, true);
	lmk_str_push(body, "\n");
	lmk_str_pushString(body, lmk_emit_typeIdentifier(enumeration->raw, false));
	lmk_str_push(body, " {\n");

	// Next, emit the placeholder parts of everything here only if this is not the ObjectLifetime class itself.

	for(int i = 0; i < enumeration->values->length; i++) {
		LmkAst* item = lmk_vec_itemAt(enumeration->values, i);

		// Emit the type of this declaration.
		lmk_str_push(body, "    ");
		lmk_str_pushString(body, lmk_emit_getIdentifier(item));
		lmk_str_push(body, ",\n");
	}

	// Push this to our declaration
	lmk_str_push(body, "};\n");

	// Push the declaration to our header.
	lmk_str_pushString(header, value);

	// Push the definition to our extra side.
	lmk_str_pushString(extra, body);
}

static inline void lmk_emit_enumFunctions(LmkASTOptimizer* this, LmkAstContext* enumeration, LmkEmissionPair pair) {
	LmkString* header = pair.header;
	LmkString* content = pair.content;

	// This is fine.

}

LmkEmissionPair lmk_emit_enum(LmkASTOptimizer* this, LmkAstContext* ast) {
	LmkString* header = lmk_str_init(null, true);
	LmkString* content = lmk_str_init(null, true);
	LmkString* extra = lmk_str_init(null, true);	

	//* First, emit the enum variants.
	lmk_emit_enumVariant(this, ast, (LmkEmissionPair) { .filename = extra, .header = header, .content = content });

	//* Second, emit the enum functions.
	lmk_emit_enumFunctions(this, ast, (LmkEmissionPair) { .filename = extra, .header = header, .content = content });

	// Return this emission par as is.
	return (LmkEmissionPair) {
		.filename = extra,
		.header = header,
		.content = content,
	};
}

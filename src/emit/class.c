#include <lmc/emit.h>

static inline void lmk_emit_classFields(LmkASTOptimizer* this, LmkAstContext* class, LmkEmissionPair pair) {
	LmkString* header = pair.header;
	LmkString* extra = pair.filename;
	LmkString* content = pair.content;

	// For the declaration of this tuple...
	LmkString* body = lmk_str_init(null, true);
	lmk_str_push(body, "\n");
	lmk_str_pushString(body, lmk_emit_typeIdentifier(class->raw, false));
	lmk_str_push(body, " {\n");

	// Next, emit the placeholder parts of everything here only if this is not the ObjectLifetime class itself.
	if(!str_equals(class->raw->id, "ObjectLifecycle"))
		lmk_str_push(body, "    LmkReflection\n");

	for(int i = 0; i < class->values->length; i++) {
		LmkAst* item = lmk_vec_itemAt(class->values, i);
		LmkAst* type = lmk_getDataType(this, this->parser, item);

		// If this is a tuple...
		if(type->type == AST_TupleType) {
			lmk_emit_tupleType(pair, type);
		}

		else if(type->type == AST_FunctionalType) {
			lmk_emit_functionalType(pair, type);
		}

		//? If this is in the same namespace as this one...
		else if(type->context == class->raw->context) {
			if(type->type == AST_EnumDeclaration) {
				LmkEmissionPair emitted = lmk_emit_enum(this, type->asContext);

				if(is_not_undefined(emitted.header)) {
					lmk_str_pushString(header, emitted.header);
				}

				if(is_not_undefined(emitted.content)) {
					lmk_str_pushString(content, emitted.content);
				}

				if(is_not_undefined(emitted.filename)) {
					lmk_str_pushString(extra, emitted.filename);
				}
			}

			else if(type->type == AST_ClassDeclaration) {
				LmkEmissionPair emitted = lmk_emit_class(this, type->asContext);

				if(is_not_undefined(emitted.header)) {
					lmk_str_pushString(header, emitted.header);
				}

				if(is_not_undefined(emitted.content)) {
					lmk_str_pushString(content, emitted.content);
				}

				if(is_not_undefined(emitted.filename)) {
					lmk_str_pushString(extra, emitted.filename);
				}
			}
		}

		// Emit the type of this declaration.
		lmk_str_push(body, "    ");
		lmk_str_pushString(body, lmk_emit_typeIdentifier(type, false));
		lmk_str_push_char(body, ' ');
		lmk_str_pushString(body, lmk_emit_getIdentifier(item));
		lmk_str_push(body, ";\n");
	}

	// Push this to our declaration
	lmk_str_push(body, "};\n");

	// Push the definition to our extra side.
	lmk_str_pushString(header, body);
}

static inline void lmk_emit_classMethods(LmkASTOptimizer* this, LmkAstContext* class, LmkEmissionPair pair) {

}

LmkEmissionPair lmk_emit_class(LmkASTOptimizer* this, LmkAstContext* class) {
	//? If this has been emitted, just return.
	if(class->raw->emitted) {
		return (LmkEmissionPair) {0};
	}
	
	LmkString* header = lmk_str_init(null, true);
	LmkString* content = lmk_str_init(null, true);
	LmkString* extra = lmk_str_init(null, true);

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
		//* First, emit the fields in this class.
		lmk_emit_classFields(this, class, (LmkEmissionPair) { .filename = extra, .header = header, .content = content });
	}

	//* First, emit the fields in this class.
	lmk_emit_classMethods(this, class, (LmkEmissionPair) { .filename = extra, .header = header, .content = content });

	// This has been emitted.
	rawClass->emitted = true;

	// Return the emission pair.
	return (LmkEmissionPair) {
		.filename = extra,
		.header = header,
		.content = content
	};
}

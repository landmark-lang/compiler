#include <lmc/emit.h>

static inline void lmk_emit_classFields(LmkASTOptimizer* this, LmkAstContext* class, LmkEmissionPair pair) {
	LmkString* header = pair.header;
	LmkString* extra = pair.filename;
	LmkString* content = pair.content;

	// For the declaration of this tuple...
	LmkString* body = lmk_str_init(null, true);
	lmk_str_push(body, "\n");
	lmk_str_pushString(body, lmk_emit_typeIdentifier(class->raw));
	lmk_str_push(body, " {\n");

	// Next, emit the placeholder parts of everything here
	lmk_str_push(body, "\t$LmkReflection\n");

	for(int i = 0; i < class->values->length; i++) {
		LmkAst* item = lmk_vec_itemAt(class->values, i);
		LmkAst* type = lmk_getDataType(this, this->parser, item);

		// If this is a tuple...
		if(type->type == AST_TupleType) {
			lmk_emit_tupleType(this, pair, type);
		}

		else if(type->type == AST_FunctionalType) {
			lmk_emit_functionalType(this, pair, type);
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
		lmk_str_pushString(body, lmk_emit_typeIdentifier(type));
		lmk_str_push_char(body, ' ');
		lmk_str_pushString(body, lmk_emit_getIdentifier(item));
		lmk_str_push(body, ";\n");
	}

	// Push this to our declaration
	lmk_str_push(body, "} __attribute__((packed));\n");

	// Push the definition to our extra side.
	lmk_str_pushString(header, body);
}

static inline void lmk_emit_classMethods(LmkASTOptimizer* this, LmkAstContext* class, LmkEmissionPair pair) {
	LmkString* header = pair.header;
	LmkString* extra = pair.filename;
	LmkString* content = pair.content;

	//? Retrieve the functions that exist at global scope..
	Vec(LmkAst*)* functions = class->functions;

	//? Let us... make magic happen.
	for(int i = 0; i < functions->length; i++) {
		// Get the next global variable...
		LmkAst* function = lmk_vec_itemAt(functions, i);
		LmkFunction* fn = function->value.asFunction;

		// Get the function itself.
		LmkAst* type = lmk_getDataType(this, this->parser, function);

		//? If this is a tuple type... we NEED to declare the type of this tuple ahead of time.
		if(type->type == AST_TupleType) {
			// Emit the tuple type declaration
			lmk_emit_tupleType(this, pair, type);
		}

		//? If this is a functional type... we NEED to declare the type first.
		else if(type->type == AST_FunctionalType) {
			// Emit the functional type declaration.
			lmk_emit_functionalType(this, pair, type);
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

		//* First, identify the declaration.
		LmkString* declaration = lmk_str_init("\n", true);
		lmk_str_pushString(declaration, lmk_emit_typeIdentifier(type));
		lmk_str_push_char(declaration, ' ');
		lmk_str_pushString(declaration, lmk_emit_getIdentifier(function));
		lmk_str_push(declaration, "(");

		// Now, it is time to push the parameters bros.
		for(int j = 0; j < fn->params->length; j++) {
			// For each parameter bro...
			LmkAst* param = lmk_vec_itemAt(fn->params, j);
			LmkAst* paramType = lmk_getDataType(this, this->parser, param);

			//? If this is a tuple type... we NEED to declare the type of this tuple ahead of time.
			if(paramType->type == AST_TupleType) {
				// Emit the tuple type declaration
				lmk_emit_tupleType(this, pair, paramType);
			}

			//? If this is a functional type... we NEED to declare the type first.
			else if(paramType->type == AST_FunctionalType) {
				// Emit the functional type declaration.
				lmk_emit_functionalType(this, pair, paramType);
			}

			//? If this is in the same namespace as this one...
			else if(paramType->context == class->raw->context) {
				if(paramType->type == AST_EnumDeclaration) {
					LmkEmissionPair emitted = lmk_emit_enum(this, paramType->asContext);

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

				else if(paramType->type == AST_ClassDeclaration) {
					LmkEmissionPair emitted = lmk_emit_class(this, paramType->asContext);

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

			// Next, emit the parameters type
			lmk_str_pushString(declaration, lmk_emit_typeIdentifier(paramType));

			//? If this is not a reference type...
			if(str_equals(param->id, "this") || 
				((paramType->flags & ASTFlag_Reference) == ASTFlag_Reference &&
				!str_equals_any(paramType->id, (char*[]) { "any", "ByteArray"}, 2))) {
				lmk_str_push_char(declaration, '*');
			}
			
			lmk_str_push_char(declaration, ' ');
			lmk_str_pushString(declaration, lmk_emit_getIdentifier(param));

			//? If this is not the end...
			if(j + 1 < fn->params->length) {
				lmk_str_push(declaration, ", "); // Throw in a comma.
			}
		}

		lmk_str_push_char(declaration, ')');

		//* Now, we can define the definition.
		LmkString* definition = lmk_str_cloneString(declaration);

		//! To the declaration, emit the semicolon and the newline.
		lmk_str_push(declaration, ";\n");

		//! To the definition, emit the opening brace and the newline.
		lmk_str_push(definition, " {\n");

		//? I fthis is a constructor, push the instance managment to this place.
		if(function->symbolType == ASTSymbol_Constructor) {
			LmkAst* dType = lmk_getDataType(this, this->parser, function);

			//? Only if this is not a scalar type.
			if(!lmk_isNumberType(dType) && !str_equals_any(dType->id, (char*[]){"any", "boolean", "fn", "ByteArray"}, 4)) {
				// Get the type identifier.
				int64_t typeId = lmk_emit_typeId(dType);

				// This is fair.
				lmk_str_push(definition, "\t$initInstance(");
				lmk_str_pushString(definition, lmk_emit_typeIdentifier(dType));
				lmk_str_push(definition, ", ");
				lmk_str_pushString(definition, str_fromInt(typeId, 10));
				lmk_str_push(definition, ")\n");
			}
		}

		//? If this is not a constructor and it returns a value...
		else if(str_equals(type->id, "fn")) {
			lmk_str_push(definition, "\t$new_Lifetime;\n");
		}

		//* Emit the body of the function.
		lmk_emit_functionBody(this, function, (LmkEmissionPair){ 
			.content = definition,
			.header = declaration,
			.filename = null
		});

		//! Push the lifetime declaration.
		if(str_equals(type->id, "fn")) {
			lmk_str_push(definition, "\t$destroy_Lifetime;\n");
		}

		//! To the definition, emit the closing brace.
		lmk_str_push(definition, "}\n");

		//* We push the declaration to the header.
		lmk_str_pushString(content, definition);

		//* We push the definition to the content...
		lmk_str_pushString(extra, declaration);
	}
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

	// This has been emitted.
	rawClass->emitted = true;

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

	//? For the platform int types.
	else if(str_equals(rawClass->id, "intptr")) {
		lmk_str_push(header, "typedef intptr_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the 16-bit integer class.
	else if(str_equals(rawClass->id, "int16")) {
		lmk_str_push(header, "typedef int16_t ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? For the unsigned platform int types.
	else if(str_equals(rawClass->id, "uintptr")) {
		lmk_str_push(header, "typedef uintptr_t ");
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

	//? For the char* types.
	else if(str_equals(rawClass->id, "ByteArray")) {
		lmk_str_push(header, "typedef std_lmk_byte* ");
		lmk_str_pushString(header, lmk_emit_getIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? If this is a reference type...
	else if(str_equals(rawClass->value.asClass->original->id, "Ref")) {
		LmkAst* innerType = lmk_vec_itemAt(rawClass->value.asClass->template->list, 0);
		
		lmk_str_push(header, "typedef ");

		if(str_equals_any(innerType->id, (char*[]) { "any", "ByteArray" }, 2) || innerType->type == AST_GenericType) {
			lmk_str_push(header, "void*");
		}

		else {
			lmk_str_pushString(header, lmk_emit_typeIdentifier(innerType));
			lmk_str_push_char(header, '*');
		}

		lmk_str_push_char(header, ' ');
		lmk_str_pushString(header, lmk_emit_typeIdentifier(rawClass));
		lmk_str_push(header, ";\n");
	}

	//? If this is nothing that we need to take extra caution about...
	else {
		//* First, emit the fields in this class.
		lmk_emit_classFields(this, class, (LmkEmissionPair) { .filename = extra, .header = header, .content = content });
	}

	//* First, emit the fields in this class.
	lmk_emit_classMethods(this, class, (LmkEmissionPair) { .filename = extra, .header = header, .content = content });

	// Return the emission pair.
	return (LmkEmissionPair) {
		.filename = extra,
		.header = header,
		.content = content
	};
}

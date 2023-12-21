#include <lmc/emit.h>

static inline void lmk_emit_enumVariant(LmkASTOptimizer* this, LmkAstContext* enumeration, LmkEmissionPair pair) {
	LmkString* header = pair.header;

	// For the declaration of this tuple...
	LmkString* body = lmk_str_init(null, true);
	lmk_str_push(body, "\n");
	lmk_str_pushString(body, lmk_emit_typeIdentifier(enumeration->raw));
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

	// Push the definition to our extra side.
	lmk_str_pushString(header, body);
}

static inline void lmk_emit_enumFunctions(LmkASTOptimizer* this, LmkAstContext* enumeration, LmkEmissionPair pair) {
	LmkString* header = pair.header;
	LmkString* content = pair.content;
	LmkString* extra = pair.filename;

	//? Retrieve the functions that exist at global scope..
	Vec(LmkAst*)* functions = enumeration->functions;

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

		//? If the type of this one is an enum type
		else if(type->type == AST_EnumDeclaration && !lmk_str_equals(type->alias, enumeration->raw->alias)) {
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

		//? If the type of this one is a class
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

		//* First, identify the declaration.
		LmkString* declaration = lmk_str_init(null, true);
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

			//? If this is an enum
			else if(paramType->type == AST_EnumDeclaration  && !lmk_str_equals(paramType->alias, enumeration->raw->alias)) {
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

			//? If this is a class.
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

			// Next, emit the parameters type
			lmk_str_pushString(declaration, lmk_emit_typeIdentifier(paramType));

			//? If this is not a reference type...
			if(str_equals(param->id, "this") && (paramType->flags & ASTFlag_Reference) != ASTFlag_Reference) {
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

		//? If this is of the type fn
		if(str_equals(type->id, "fn")) {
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
		lmk_str_push(definition, "}\n\n");

		//* We push the declaration to the header.
		lmk_str_pushString(content, definition);

		//* We push the definition to the content...
		lmk_str_pushString(extra, declaration);
	}
}

LmkEmissionPair lmk_emit_enum(LmkASTOptimizer* this, LmkAstContext* ast) {
	if(ast->raw->emitted) {
		return (LmkEmissionPair) {0};
	}

	LmkString* header = lmk_str_init(null, true);
	LmkString* content = lmk_str_init(null, true);
	LmkString* extra = lmk_str_init(null, true);	

	//* First, emit the enum variants.
	lmk_emit_enumVariant(this, ast, (LmkEmissionPair) { .filename = extra, .header = std_lmk_base.header, .content = content });

	//* Second, emit the enum functions.
	lmk_emit_enumFunctions(this, ast, (LmkEmissionPair) { .filename = extra, .header = header, .content = content });

	//! This has now been emitted.
	ast->raw->emitted = true;

	// Return this emission par as is.
	return (LmkEmissionPair) {
		.filename = extra,
		.header = header,
		.content = content,
	};
}

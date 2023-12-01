#include <lmc/emit.h>

static inline LmkString* lmk_emit_getInternalIdentifer(LmkAst* ast) {
	if(lmk_isNumberType(ast) || str_equals_any(ast->id, (char*[]){ 
		"any",
		"string",
		"LmkSymbol",
		"List",
		"Vector",
		"KeyPair",
		"Map",
		"ByteArray",
		"CharArray",
		"Pointer",
		"Nullable",
		"Arena",
		"Runnable",
		"Stream",
		"fn",
		"boolean"
	}, 16)) {
		LmkString* id = lmk_str_init("std_lmk_", true);
		lmk_str_pushString(id, ast->id);
		return id;
	}

	return null;
}

static inline LmkString* lmk_str_toString(int64_t i) {
	char buffer[512];
	memset(buffer, 0, 512);
	snprintf(buffer, 512, "%ld", i);
	return str_clone(buffer);
}

boolean lmk_emit_isReferenceType(LmkAst* ast) {
	return ast->type == AST_ClassDeclaration 
		&& !lmk_isNumberType(ast)
		&& !str_equals_any(ast->id, (char*[]){"any", "boolean", "fn", "CharArray", "ByteArray"}, 5);
}

LmkString* lmk_emit_addressOf(LmkAst* ast) {
	char buffer[64];
	memset(buffer, 0, 64);
	snprintf(buffer, 64, "%p", ast);
	return str_clone(buffer);
}

LmkString* lmk_emit_getIdentifier(LmkAst* ast) {
	if(ast->type == AST_Namespace) {
		LmkString* id = lmk_str_cloneString(ast->alias);
		lmk_str_replace(id, str_clone("::"), str_clone("_"));
		return id;
	}

	else if(ast->type == AST_ClassDeclaration) {
		// Get the internal type identifier....
		LmkString* id = lmk_emit_getInternalIdentifer(ast);

		//? If this is undefined.
		if(is_undefined(id)) {
			id = lmk_str_init("type_", true);
			lmk_str_pushString(id, lmk_emit_addressOf(ast->context));
			lmk_str_push_char(id, '_');
			
			// If this is generic...
			if(lmk_str_contains(ast->id, str_clone("<"))) {
				lmk_str_pushString(id, ast->value.asClass->original->id);
				lmk_str_push_char(id, '_');
				lmk_str_pushString(id, lmk_emit_addressOf(ast));
			}

			// Else, just push this as is.
			else {
				lmk_str_pushString(id, ast->id);
			}
		}

		return id;
	}

	else if(ast->type == AST_EnumDeclaration) {
		// Get the internal type identifier....
		LmkString* id = lmk_emit_getInternalIdentifer(ast);

		//? If this is undefined.
		if(is_undefined(id)) {
			id = lmk_str_init("enum_", true);
			lmk_str_pushString(id, lmk_emit_addressOf(ast->context));
			lmk_str_push_char(id, '_');
			lmk_str_pushString(id, ast->id);
		}

		return id;
	}

	else if(ast->type == AST_GenericType) {
		return str_clone("std_lmk_any");
	}

	else if(ast->type == AST_FunctionalType) {
		LmkString* id = lmk_str_init(null, true);

		// This is the type we need. 
		lmk_str_push(id, "Fn_");
		lmk_str_pushString(id, lmk_emit_addressOf(ast));

		// Return it.
		return id;
	}

	else if(ast->type == AST_TupleType) {
		LmkString* id = str_clone("tuple_");
		lmk_str_pushString(id, lmk_emit_addressOf(ast));
		return id;
	}

	else if(ast->type == AST_VariableDeclaration) {
		LmkString* id = lmk_str_init(null,true);

		//? If this is in a namespace...
		if(ast->parent->type == AST_Namespace) {
			// Create a global identifier to make sure we do not mix it up with some other variable.
			lmk_str_push(id, "global_");
			lmk_str_pushString(id, lmk_emit_addressOf(ast->parent));
			lmk_str_push_char(id, '_');
		}

		//? If this comes from an enum
		if(ast->symbolType == ASTSymbol_Literal && ast->parent->type == AST_EnumDeclaration) {
			// Create a global identifier to make sure we do not mix it up with some other value or enum variant.
			lmk_str_push(id, "var_");
			lmk_str_pushString(id, lmk_emit_addressOf(ast->parent));
			lmk_str_push_char(id, '_');
		}

		// Push this out.
		lmk_str_pushString(id, ast->id);

		// Return what we have build.
		return id;
	}

	else if(ast->type == AST_FunctionDeclaration) {
		LmkString* id = lmk_str_init(null,true);

		//? If this is in a namespace...
		if(
			ast->parent->type == AST_Namespace && (ast->scope & ASTScope_Local) != ASTScope_Local 
			&& (ast->flags & ASTFlag_External) != ASTFlag_External && (ast->flags & ASTFlag_Exported) != ASTFlag_Exported) {
			// Create a global identifier to make sure we do not mix it up with some other variable.
			lmk_str_push(id, "__fn_");
			lmk_str_pushString(id, lmk_emit_addressOf(ast->parent));
			lmk_str_push_char(id, '_');
		}

		//? If this function is the child of a class declaration...
		if(ast->parent->type == AST_ClassDeclaration) {
			lmk_str_pushString(id, ast->parent->value.asClass->original->id);
			lmk_str_push_char(id, '_');
			lmk_str_pushString(id, lmk_emit_addressOf(ast->parent));
			lmk_str_push_char(id, '_');
		}

		// Push this out.
		lmk_str_pushString(id, ast->id);

		if(ast->parent->type == AST_ClassDeclaration) {
			lmk_str_push_char(id, '_');
			lmk_str_pushString(id, lmk_emit_addressOf(ast));
		}

		// Return what we have build.
		return id;
	}

	return null;
}

LmkString* lmk_emit_typeIdentifier(LmkAst* ast) {
	LmkString* id = lmk_str_init(null, true);

	if(ast->type == AST_EnumDeclaration) {
		lmk_str_push(id, "enum ");
	}

	else if(
		(ast->type == AST_ClassDeclaration || ast->type == AST_TupleType) 
		&& !lmk_isNumberType(ast) && !str_equals_any(ast->id, (char*[]){"any", "boolean", "fn", "CharArray", "ByteArray"}, 5)) {
		lmk_str_push(id, "struct ");
	}

	// Push this.
	lmk_str_pushString(id, lmk_emit_getIdentifier(ast));

	return id;
}

void lmk_emit_functionalType(LmkASTOptimizer* this, LmkEmissionPair pair, LmkAst* ast) {
	LmkString* target = pair.header;
	LmkString* oHeader = target;
	LmkString* oContent = pair.content;
	LmkString* oExtra = pair.filename;

	// Extract the functional type...
	LmkFunctionalType* fnType = ast->value.asFunctionalType;

	// First, push the typedef keyword.
	LmkString* header = lmk_str_init("\ntypedef ", true);

	// Next, push the functional type identifier to it.
	lmk_str_pushString(header, lmk_emit_typeIdentifier(fnType->returnType));
	lmk_str_push(header, " (*Fn_");
	lmk_str_pushString(header, lmk_emit_addressOf(ast));
	lmk_str_push(header, ")(");

	// Let's do this.
	for(int i = 0; i < fnType->params->length; i++) {
		LmkAst* type = lmk_vec_itemAt(fnType->params, i);

		//? If this is a tuple type
		if(type->type == AST_TupleType) {
			lmk_emit_tupleType(this, pair, type);
		}

		//? If this is a functional type.
		else if(type->type == AST_FunctionalType) {
			lmk_emit_functionalType(this, pair, type);
		}

		//? If this is in the same namespace as this one...
		else if(type->context == ast->context) {
			if(type->type == AST_EnumDeclaration) {
				LmkEmissionPair emitted = lmk_emit_enum(this, type->asContext);

				if(is_not_undefined(emitted.header)) {
					lmk_str_pushString(oHeader, emitted.header);
				}

				if(is_not_undefined(emitted.content)) {
					lmk_str_pushString(oContent, emitted.content);
				}

				if(is_not_undefined(emitted.filename)) {
					lmk_str_pushString(oExtra, emitted.filename);
				}
			}

			else if(type->type == AST_ClassDeclaration) {
				LmkEmissionPair emitted = lmk_emit_class(this, type->asContext);

				if(is_not_undefined(emitted.header)) {
					lmk_str_pushString(oHeader, emitted.header);
				}

				if(is_not_undefined(emitted.content)) {
					lmk_str_pushString(oContent, emitted.content);
				}

				if(is_not_undefined(emitted.filename)) {
					lmk_str_pushString(oExtra, emitted.filename);
				}
			}
		}

		//? This is fair...
		lmk_str_pushString(header, lmk_emit_typeIdentifier(type));

		//? If this is not the end...
		if(i + 1 < fnType->params->length) {
			lmk_str_push(header, ", "); // Throw in a comma.
		}
	}

	// Close it up.
	lmk_str_push(header, ");\n");

	// Commit this to our target.
	lmk_str_pushString(target, header);
}

void lmk_emit_tupleType(LmkASTOptimizer* this, LmkEmissionPair pair, LmkAst* ast) {
	LmkString* header = pair.header;
	LmkString* oHeader = header;
	LmkString* oContent = pair.content;
	LmkString* oExtra = pair.filename;

	// For the declaration of this tuple...
	LmkString* value = lmk_str_init(null, true);
	lmk_str_push(value, "\n");
	lmk_str_pushString(value, lmk_emit_typeIdentifier(ast));
	lmk_str_push(value, " {\n");

	for(int i = 0; i < ast->value.children->length; i++) {
		LmkAst* type = lmk_vec_itemAt(ast->value.children, i);

		// If this is a tuple...
		if(type->type == AST_TupleType) {
			lmk_emit_tupleType(this, pair, type);
		}

		else if(type->type == AST_FunctionalType) {
			lmk_emit_functionalType(this, pair, type);
		}

		//? If this is in the same namespace as this one...
		else if(type->context == ast->context) {
			if(type->type == AST_EnumDeclaration) {
				LmkEmissionPair emitted = lmk_emit_enum(this, type->asContext);

				if(is_not_undefined(emitted.header)) {
					lmk_str_pushString(oHeader, emitted.header);
				}

				if(is_not_undefined(emitted.content)) {
					lmk_str_pushString(oContent, emitted.content);
				}

				if(is_not_undefined(emitted.filename)) {
					lmk_str_pushString(oExtra, emitted.filename);
				}
			}

			else if(type->type == AST_ClassDeclaration) {
				LmkEmissionPair emitted = lmk_emit_class(this, type->asContext);

				if(is_not_undefined(emitted.header)) {
					lmk_str_pushString(oHeader, emitted.header);
				}

				if(is_not_undefined(emitted.content)) {
					lmk_str_pushString(oContent, emitted.content);
				}

				if(is_not_undefined(emitted.filename)) {
					lmk_str_pushString(oExtra, emitted.filename);
				}
			}
		}

		// Emit the type of this declaration.
		lmk_str_push(value, "    ");
		lmk_str_pushString(value, lmk_emit_typeIdentifier(type));
		lmk_str_push(value, " $");
		lmk_str_pushString(value, lmk_str_toString(i));
		lmk_str_push(value, ";\n");
	}

	// Push this to our declaration
	lmk_str_push(value, "};\n");

	// Push the declaration to our header.
	lmk_str_pushString(header, value);
}

void lmk_emit_variableDeclaration(LmkASTOptimizer* this,  LmkAst* variable, LmkEmissionPair pair) {
	LmkString* content = pair.content;

	// Let's emit the first part of this which is the return type.
	LmkAst* varType = lmk_getDataType(this, this->parser, variable);

	//? If this is a tuple type... we NEED to declare the type of this tuple ahead of time.
	if(varType->type == AST_TupleType) {
		// Emit the tuple type declaration
		lmk_emit_tupleType(this, pair, varType);
	}

	//? If this is a functional type... we NEED to declare the type first.
	else if(varType->type == AST_FunctionalType) {
		// Emit the functional type declaration. 
		lmk_emit_functionalType(this, pair, varType);
	}

	// Emit the variable declaration in the content itself.
	lmk_str_pushString(content, lmk_emit_typeIdentifier(varType));
	lmk_str_push_char(content, ' ');
	lmk_str_pushString(content, lmk_emit_getIdentifier(variable));
	lmk_str_push(content, ";\n");
}

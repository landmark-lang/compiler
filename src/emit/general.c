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
		"ObjectLifecycle",
		"Pointer",
		"Nullable",
		"Arena",
		"Runnable",
		"Stream",
		"fn",
		"boolean"
	}, 15)) {
		LmkString* id = lmk_str_init("std_lmk_", true);
		lmk_str_pushString(id, ast->id);
		return id;
	}

	return null;
}

boolean lmk_emit_isReferenceType(LmkAst* ast) {
	return ast->type == AST_ClassDeclaration 
		&& !lmk_isNumberType(ast)
		&& !str_equals_any(ast->id, (char*[]){"any", "boolean", "fn"}, 3);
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
			// Create a global identifier to make sure we do not mix it up with some other function.
			lmk_str_push(id, "global_");
			lmk_str_pushString(id, lmk_emit_addressOf(ast->parent));
			lmk_str_push_char(id, '_');
		}

		// Push this out.
		lmk_str_pushString(id, ast->id);

		// Return what we have build.
		return id;
	}

	return null;
}

LmkString* lmk_emit_typeIdentifier(LmkASTOptimizer* this, LmkAst* ast) {
	LmkString* id = lmk_str_init(null, true);

	if(ast->type == AST_EnumDeclaration) {
		lmk_str_push(id, "enum ");
	}

	else if(
		(ast->type == AST_ClassDeclaration || ast->type == AST_TupleType) 
		&& !lmk_isNumberType(ast) && !str_equals_any(ast->id, (char*[]){"any", "boolean", "fn"}, 3)) {
		lmk_str_push(id, "struct ");
	}

	// Push this.
	lmk_str_pushString(id, lmk_emit_getIdentifier(ast));

	// If this is a reference type...
	if(
		ast->type == AST_ClassDeclaration 
		&& !lmk_isNumberType(ast) && !str_equals_any(ast->id, (char*[]){"any", "boolean", "fn"}, 3)) {
		lmk_str_push_char(id, '*'); // Ad the pointer symbol
	}

	return id;
}

LmkEmissionPair lmk_emit_expression(LmkASTOptimizer* this, LmkAstContext* ast) {
	LmkString* header = lmk_str_init(null, true);
	LmkString* content = lmk_str_init(null, true);

	// Return this emission pair as is.
	return (LmkEmissionPair) {
		.header = header,
		.content = content,
		.filename = null
	};
}

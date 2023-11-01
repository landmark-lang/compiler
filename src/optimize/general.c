#include <lmc/optimize.h>
#include <lmc/console.h>
#include <lmk/alloc_tracker.h>

LmkASTOptimizer* lmk_opt_init() {
	LmkASTOptimizer* opt = lmk_alloc_alloc(__arena, sizeof(LmkASTOptimizer));
	opt->targetNames = lmk_table_init(1024 * 32, TypeAny);
	opt->contexts = lmk_vec_init(TypePointer);
	return opt;
}

LmkAstContext* lmk_context_init() {
	LmkAstContext* context = lmk_alloc_alloc(__arena, sizeof(LmkAstContext));
	context->values = null;
	context->functions = null;
	context->raw = null;
	context->types = null;
	return context;	
}

static inline LmkString* lmk_opt_getAttributeRuntimeId(LmkAst* ast) {
	LmkString* value = lmk_str_init(null, true);

	// If this is the 
	if(str_equals(ast->context->alias, "std::lmk::attr")) {
		lmk_str_push(value, "std_lmk_");
	}

	// This is fair enough.
	else {
		// Create and clean out the buffer.
		char buffer[32];
		memset(buffer, 0, 32);

		// This is another thing worth doing.
		snprintf(buffer, 32, "%p", ast);

		// Push these to the result.
		lmk_str_push(value, "attr_");
		lmk_str_push(value, buffer);
		lmk_str_push_char(value, '_');
	}

	// Push the end of it.
	lmk_str_pushString(value, ast->id);

	// Return this result.
	return value;
}

static inline LmkString* lmk_opt_getClassRuntimeId(LmkAst* ast) {
	LmkString* value = lmk_str_init(null, true);

	// If this is the 
	if(str_equals(ast->context->alias, "std::lmk::base")) {
		lmk_str_push(value, "std_lmk_");
	}

	// This is fair enough.
	else {
		// Create and clean out the buffer.
		char buffer[32];
		memset(buffer, 0, 32);

		// This is another thing worth doing.
		snprintf(buffer, 32, "%p", ast);

		// Push these to the result.
		lmk_str_push(value, "type_");
		lmk_str_push(value, buffer);
		lmk_str_push_char(value, '_');
	}

	// Push the end of it.
	lmk_str_pushString(value, ast->id);

	// Return this result.
	return value;
}

static inline LmkString* lmk_opt_getBaseRuntimeId(LmkAst* ast) {
	LmkString* value = lmk_str_init(null, true);

	// If this is the 
	if(str_equals(ast->context->alias, "std::lmk::base")) {
		lmk_str_push(value, "std_lmk_");
	}

	// This is fair enough.
	else {
		// Create and clean out the buffer.
		char buffer[32];
		memset(buffer, 0, 32);

		// This is another thing worth doing.
		snprintf(buffer, 32, "%p", ast);

		// Push these to the result.
		lmk_str_push(value, "interface_");
		lmk_str_push(value, buffer);
		lmk_str_push_char(value, '_');
	}

	// Push the end of it.
	lmk_str_pushString(value, ast->id);

	// Return this result.
	return value;
}

static inline LmkString* lmk_opt_getEnumRuntimeId(LmkAst* ast) {
	LmkString* value = lmk_str_init(null, true);

	// If this is the 
	if(str_equals(ast->context->alias, "std::lmk::base")) {
		lmk_str_push(value, "std_lmk_");
	}

	// This is fair enough.
	else {
		// Create and clean out the buffer.
		char buffer[32];
		memset(buffer, 0, 32);

		// This is another thing worth doing.
		snprintf(buffer, 32, "%p", ast);

		// Push these to the result.
		lmk_str_push(value, "enum_");
		lmk_str_push(value, buffer);
		lmk_str_push_char(value, '_');
	}

	// Push the end of it.
	lmk_str_pushString(value, ast->id);

	// Return this result.
	return value;
}

static inline LmkString* lmk_opt_getFunctionRuntimeId(LmkAst* ast) {
	LmkString* value = lmk_str_init(null, true);

	// If this is the 
	if(str_equals(ast->context->alias, "std::lmk::base")) {
		lmk_str_push(value, "std_lmk_");
	}

	// This is fair enough.
	else {
		// Create and clean out the buffer.
		char buffer[32];
		memset(buffer, 0, 32);

		// This is another thing worth doing.
		snprintf(buffer, 32, "%p", ast);

		// Push these to the result.
		lmk_str_push(value, "fn_");
		lmk_str_push(value, buffer);
		lmk_str_push_char(value, '_');
	}

	// Push the end of it.
	lmk_str_pushString(value, ast->id);

	// Return this result.
	return value;
}

static inline LmkString* lmk_opt_getTupleTypeRuntimeId(LmkASTOptimizer* this, LmkAst* ast) {
	LmkString* value = lmk_str_init(null, true);

	// If this is the 
	if(str_equals(ast->context->alias, "std::lmk::base")) {
		lmk_str_push(value, "std_lmk_");
	}

	// This is fair enough.
	else {
		// Create and clean out the buffer.
		char buffer[32];
		memset(buffer, 0, 32);

		// This is another thing worth doing.
		snprintf(buffer, 32, "%p", ast);

		// Push these to the result.
		lmk_str_push(value, "tuple_");
		lmk_str_push(value, buffer);
		lmk_str_push_char(value, '_');
	}

	// Push the end of it.
	lmk_str_pushString(value, ast->id);

	// Let's try putting this inside the type table. This would not work if you already have something
	// similar in store.
	lmk_table_insert(this->targetNames, ast->alias, TypeAny, (LmkMapValue){ .as_ref = ast });

	// Return this result.
	return value;
}

static inline LmkString* lmk_opt_getGlobalRuntimeId(LmkAst* ast) {
	LmkString* value = lmk_str_init(null, true);

	// If this is the 
	if(lmk_str_startsWith(ast->context->alias, str_clone("std::"))) {
		lmk_str_push(value, "std_lmk_");
	}

	// This is fair enough.
	else {
		// Create and clean out the buffer.
		char buffer[32];
		memset(buffer, 0, 32);

		// This is another thing worth doing.
		snprintf(buffer, 32, "%p", ast);

		// Push these to the result.
		lmk_str_push(value, "global_");
		lmk_str_push(value, buffer);
		lmk_str_push_char(value, '_');
	}

	// Push the end of it.
	lmk_str_pushString(value, ast->id);

	// Return this result.
	return value;
}

LmkString* lmk_opt_getRuntimeId(LmkASTOptimizer* this, LmkAst* ast) {
	//? This is fair enough
	if(ast->type == AST_AttributeDeclaration) {
		return lmk_opt_getAttributeRuntimeId(ast);
	}

	//? Do this class declaration thing.
	else if(ast->type == AST_ClassDeclaration) {
		return lmk_opt_getClassRuntimeId(ast);
	}

	else if(ast->type == AST_BaseDeclaration) {
		return lmk_opt_getBaseRuntimeId(ast);
	}

	else if(ast->type == AST_EnumDeclaration) {
		return lmk_opt_getEnumRuntimeId(ast);
	}

	else if(ast->type == AST_FunctionDeclaration) {
		return lmk_opt_getFunctionRuntimeId(ast);
	}

	else if(ast->type == AST_TupleType) {
		return lmk_opt_getTupleTypeRuntimeId(this, ast);
	}

	else if(ast->type == AST_VariableDeclaration) {
		return lmk_opt_getGlobalRuntimeId(ast);
	}

	else {
		printf("Cause: '%d'\n", ast->type);
		__lmkPrintError(ast->source, "Unexpected AST type.", ast->line, ast->column, true);
	}

	// This is fair enough.
	return null;
}

LmkAstContext* lmk_opt_optimizeNamespace(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// Print this result.
	LmkAstContext* result = lmk_context_init();

	// Initialize the context fields.
	result->functions = lmk_vec_init(TypePointer);
	result->types = lmk_vec_init(TypePointer);
	result->values = lmk_vec_init(TypePointer);

	// Let us iterate on each 
	for(int i = 0; i < ast->value.asNamespace->children->length; i++) {
		// This is it.
		LmkAst* current = lmk_vec_itemAt(ast->value.asNamespace->children, i);

		//? If this is a class...
		if(current->type == AST_ClassDeclaration) {
			lmk_vec_push(result->types, lmk_opt_optimizeClass(this, parser, current));
		}

		//? If this is an attribute declaration
		else if(current->type == AST_AttributeDeclaration) {
			lmk_vec_push(result->types, lmk_opt_optimizeAttribute(this, parser, current));
		}

		//? If this is a base declaration
		else if(current->type == AST_BaseDeclaration) {
			lmk_vec_push(result->types, lmk_opt_optimizeBase(this, parser, current));
		}

		//? If this is an enum declaration
		else if(current->type == AST_EnumDeclaration) {
			lmk_vec_push(result->types, lmk_opt_optimizeEnum(this, parser, current));
		}

		//? If this is a function declaration
		else if(current->type == AST_FunctionDeclaration) {
			lmk_vec_push(result->functions, lmk_opt_optimizeFunction(this, parser, current));
		}

		//? Print out the variable declaration
		else if(current->type == AST_VariableDeclaration) {
			lmk_vec_push(result->values, lmk_opt_optimizeVariableDeclaration(this, parser, current));
		}

		//? If this is an import skip it.
		else if(current->type == AST_Namespace) {}

		//? Address this unexpected development.
		else {
			printf("\nCause: %d\n", current->type);
			__lmkPrintError(current->source, "Unexpected symbol inside a namespace.", current->line, current->column, true);
		}
	}

	// This is fair.
	return result;
}

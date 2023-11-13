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

inline static LmkTemplate* lmk_template_init() {
	LmkTemplate* template = lmk_alloc_alloc(__arena, sizeof(LmkTemplate));
	template->isDeclaration = true;
	template->list = lmk_vec_init(TypePointer);
	template->unsatisfiedEntries = 0;
	template->value = lmk_str_init(null, true);
	return template;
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
	result->raw = ast;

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
		else if(current->type == AST_Namespace) {
			lmk_vec_push(result->types, lmk_opt_optimizeNamespace(this, parser, current));
		}

		//? Address this unexpected development.
		else {
			printf("\nCause: %d\n", current->type);
			__lmkPrintError(current->source, "Unexpected symbol inside a namespace.", current->line, current->column, true);
		}
	}

	// This is fair.
	return result;
}

static inline LmkAst* lmk_getTupleType(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// Initialize the tuple type.
	LmkAst* type = lmk_ast_init(AST_TupleType, ast->parent, ast->context, ast->line, ast->column);
	LmkVector* items = ast->value.children;

	// Push the tuple type forward.
	lmk_str_push(type->alias, "tuple(");

	// This is fair.
	for(int i = 0; i < items->length; i++) {
		//* Fetch the child.
		LmkAst* child = lmk_vec_itemAt(items, i);

		//* Optimize the child expression again.
		lmk_opt_optimizeExpression(this, parser, child);

		//* After fixing up the item...
		LmkAst* dataType = lmk_getDataType(this, parser, child);
		LmkString* typename = dataType->alias;

		//* Let's be fair.
		lmk_vec_push(type->value.children, dataType);
		lmk_str_pushString(type->alias, typename);

		if(i != items->length - 1) {
			lmk_str_push(type->alias, ", ");
		}
	}

	// Push this to the end of it.
	lmk_str_push_char(type->alias, ')');

	// Return this here.
	return type;
}

static inline LmkAst* lmk_getArrayType(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	//* First, create the template.
	LmkTemplate* template = lmk_template_init();
	lmk_str_push_char(template->value, '<');

	// The list of items inside this array literal.
	Vec(LmkAst*)* items = ast->value.children;

	// The class for lists.
	LmkAst* original = lmk_parser_getSymbol(parser, ast->context, str_clone("List"));

	//* This is where we keep the current type.
	LmkAst* type = null;

	//* The alias of this type.
	LmkString* typeId = lmk_str_init("List", true);

	//? For each item in this range.
	for(int  i = 0; i < items->length; i++) {
		// Get the item in this position.
		LmkAst* item = lmk_vec_itemAt(items, i);

		// Fix up this item.
		lmk_opt_optimizeExpression(this, parser, item);

		// Next, get the data type of the fixed expression.
		LmkAst* itemType = lmk_getDataType(this, parser, item);

		//? If we have not yet defined the type of this item...
		if(is_undefined(type)) {
			type = itemType; // Set this to be the right value.
		}

		//? If this is not the same type we expect to see...
		else if(!lmk_str_equals(type->alias, itemType->alias)) {
			char buffer[512];
			snprintf(buffer, 512, "Unexpected type in a static list literal. Expected to see '%s' but got '%s'", lmk_str_toCString(type->alias), lmk_str_toCString(itemType->alias));
			__lmkPrintError(item->source, buffer, item->line, item->column, true);
		}
	}

	//* Fair enough.
	lmk_vec_push(template->list, type);
	lmk_str_pushString(template->value, type->alias);
	lmk_str_push_char(template->value, '>');
	lmk_str_pushString(typeId, template->value);
	LmkAst* found = lmk_parser_getSymbol(parser, ast->context, typeId);

	//? If we found this.
	if(is_not_undefined(found)) {
		return found;
	}

	//* Since we did not find anything...
	return lmk_parser_substituteTypeTemplate(parser, ast->context, original, template);
}

LmkString* lmk_getTypename(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	if(is_undefined(ast)) {
		return null;
	}

	else if(ast->type == AST_Identifier) {
		return ast->value.asIdentifier->typename;
	}

	else if(ast->type == AST_FunctionArgument) {
		return lmk_getTypename(this, parser, ast->value.asArgument);
	}

	else if(ast->type == AST_FunctionCall) {
		return ast->value.asFunctionCall->typename;
	}

	else if(ast->type == AST_FunctionDeclaration) {
		return ast->value.asFunction->typename;
	}

	else if(ast->type == AST_Expression || ast->type == AST_StaticReference || ast->type == AST_ObjectReference) {
		return ast->value.asExpression->typename;
	}

	else if(ast->type == AST_ArrayLiteral) {
		return lmk_getArrayType(this, parser, ast)->alias;
	}

	else if(ast->type == AST_TupleLiteral) {
		return lmk_getTupleType(this, parser, ast)->alias;
	}

	else {
		return ast->value.asValue->typename;
	}
}

LmkAst* lmk_getDataType(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	if(is_undefined(ast)) {
		return null;
	}

	else if(ast->type == AST_Identifier) {
		return ast->value.asIdentifier->typeClass;
	}

	else if(ast->type == AST_FunctionArgument) {
		return lmk_getDataType(this, parser, ast->value.asArgument);
	}

	else if(ast->type == AST_FunctionCall) {
		return ast->value.asFunctionCall->returnType;
	}

	else if(ast->type == AST_FunctionDeclaration) {
		return ast->value.asFunction->returnType;
	}

	else if(ast->type == AST_Expression || ast->type == AST_StaticReference || ast->type == AST_ObjectReference) {
		return ast->value.asExpression->typeClass;
	}

	else if(ast->type == AST_ArrayLiteral) {
		return lmk_getArrayType(this, parser, ast);
	}

	else if(ast->type == AST_TupleLiteral) {
		return lmk_getTupleType(this, parser, ast);
	}

	else {
		return ast->value.asValue->typeClass;
	}
}

LmkValueType lmk_getValueType(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	if(is_undefined(ast)) {
		return ValueType_Concrete;
	}

	else if(ast->type == AST_Identifier) {
		return ast->value.asIdentifier->type;
	}

	else if(ast->type == AST_FunctionArgument) {
		return lmk_getValueType(this, parser, ast->value.asArgument);
	}

	else if(ast->type == AST_FunctionCall) {
		return lmk_getValueType(this, parser, ast->value.asFunctionCall->parent);
	}

	else if(ast->type == AST_FunctionDeclaration) {
		return ast->value.asFunction->type;
	}

	else if(ast->type == AST_Expression || ast->type == AST_StaticReference || ast->type == AST_ObjectReference) {
		return ast->value.asExpression->type;
	}

	else if(ast->type == AST_ArrayLiteral) {
		return ValueType_Concrete;
	}

	else if(ast->type == AST_TupleLiteral) {
		return ValueType_Tuple;
	}

	else {
		return ast->value.asValue->type;
	}
}

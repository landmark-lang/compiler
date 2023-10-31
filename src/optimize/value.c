#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/optimize.h>
#include <lmk/alloc_tracker.h>

inline static LmkTemplate* lmk_template_init() {
	LmkTemplate* template = lmk_alloc_alloc(__arena, sizeof(LmkTemplate));
	template->isDeclaration = true;
	template->list = lmk_vec_init(TypePointer);
	template->unsatisfiedEntries = 0;
	template->value = lmk_str_init(null, true);
	return template;
}

static inline LmkAst* lmk_getTupleType(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// Initialize the tuple type.
	LmkAst* type = lmk_ast_init(AST_TupleType, ast->context, ast->line, ast->column, ast->context->source);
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

		//? If this is not already in the ANY state and the item type does not match what we know.
		else if(!str_equals(type->id, "any") && !lmk_str_equals(type->alias, itemType->alias)) {
			type = lmk_parser_getClassDeclaration(parser, ast->context, str_clone("any"));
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

static inline void lmk_opt_optimizeArrayLiteral(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// Initialize the tuple type.
	LmkVector* items = ast->value.children;

	// This is fair.
	for(int i = 0; i < items->length; i++) {
		//* Fetch the child.
		LmkAst* child = lmk_vec_itemAt(items, i);

		//* Fix up the item.
		lmk_opt_optimizeExpression(this, parser, child);
	}
}

static inline void lmk_opt_optimizeExpressionUnit(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	//? If this is an object reference.
	if(ast->type == AST_ObjectReference) {
		lmk_opt_optimizeObjectReference(this, parser, ast);
	}

	//? If this is a static reference.
	else if(ast->type == AST_StaticReference) {
		lmk_opt_optimizeStaticReference(this, parser, ast);
	}

	//? If this is an expression.
	else if(ast->type == AST_Expression) {
		lmk_opt_optimizeExpression(this, parser, ast);
	}

	//? If this is a tuple literal.
	else if(ast->type == AST_TupleLiteral) {
		lmk_opt_optimizeTupleLiteral(this, parser, ast);
	}

	//? If this is an array literal.
	else if(ast->type == AST_ArrayLiteral) {
		lmk_opt_optimizeArrayLiteral(this, parser, ast);
	}

	//? If this is a literal... we do nothing.
	else if(ast->symbolType == ASTSymbol_Literal) {}

	//? If this is a function as value...
	else if(ast->type == AST_FunctionDeclaration) {
		lmk_opt_optimizeFunction(this, parser, ast);
	}

	//? Optimize this function call
	else if(ast->type == AST_FunctionCall) {
		lmk_opt_optimizeFunctionCall(this, parser, ast);
	}

	//? If this is an identifier
	else if(ast->type == AST_Identifier) {}

	//! If this does not make sense in an expression...
	else {
		__lmkPrintError(ast->source, "Unexpected expression.", ast->line, ast->column, true);
	}
}

static inline void lmk_opt_optimizeAssignmentExpression(LmkASTOptimizer* this, LmkParser* parser, LmkExpression* expr) {
	if(expr->op == ASTOp_InlineAssign) {
		return; // We do nothing.
	}
}

static inline void lmk_opt_optimizeSubscriptGet(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// TODO| In any subscript operation, we are really only checking one thing. That is IF the type of the
	// TODO| expression on the left hand side implements the IndexedCollection<T> base for the given type.
	// TODO| It is a requirement.

	//! Free this up.
	lmk_alloc_free(__arena, ast->value.asExpression);

	//* Allocate the function call.
	ast->value.asFunctionCall = lmk_alloc_alloc(__arena, sizeof(LmkFunctionCall));
	LmkFunctionCall* fnCall = ast->value.asFunctionCall;
}

static inline void lmk_opt_optimizeSubscriptSet(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// TODO| In any subscript operation, we are really only checking one thing. That is IF the type of the
	// TODO| expression on the left hand side implements the IndexedCollection<K, V> base for the given type.
	// TODO| What we actually invoke here is the IndexedCollection<K, V>::this.set(index, value)

	//! Free this up.
	lmk_alloc_free(__arena, ast->value.asExpression);

	//* Allocate the function call.
	ast->value.asFunctionCall = lmk_alloc_alloc(__arena, sizeof(LmkFunctionCall));
	LmkFunctionCall* fnCall = ast->value.asFunctionCall;
}

static inline void lmk_opt_optimizeTypecast(LmkASTOptimizer* this, LmkParser* parser, LmkExpression* expr) {

}

LmkString* lmk_getTypename(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	if(is_undefined(ast)) {
		return null;
	}

	else if(ast->type == AST_Identifier) {
		return lmk_getTypename(this, parser, ast->value.tagged);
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
		return lmk_getDataType(this, parser, ast->value.tagged);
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
		return lmk_getValueType(this, parser, ast->value.tagged);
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

void lmk_opt_optimizeObjectReference(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// There is something particularly strange about how these references actually work in Landmark.
	// This just goes to show that the right structure to use in this place was in fact a linked list.
	LmkExpression* ref = ast->value.asExpression;
	
	// Let's check the left hand side. The left hand side MUST be set.
	LmkAst* type = lmk_getDataType(this, parser, ref->lhs);

	// If this is undefined.
	if(is_undefined(type)) {
		__lmkPrintError(ref->lhs->source, "The left hand side of this object reference does not have a designated type.", ref->lhs->line, ref->lhs->column, true);
	}

	//* Since we know the left hand side works beautifully well now... we can go on.

}

void lmk_opt_optimizeTupleLiteral(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// Initialize the tuple type.
	LmkVector* items = ast->value.children;

	// This is fair.
	for(int i = 0; i < items->length; i++) {
		//* Fetch the child.
		LmkAst* child = lmk_vec_itemAt(items, i);

		//* Fix up the item.
		lmk_opt_optimizeExpression(this, parser, child);
	}
}

void lmk_opt_optimizeStaticReference(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {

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

void lmk_opt_optimizeExpression(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	//? If this is not an expression but an expression unit...
	if(ast->type != AST_Expression) {
		lmk_opt_optimizeExpressionUnit(this, parser, ast); 
		return; //! Finish here and end.
	}

	//? If this expression is already bound to a type.
	if(is_not_undefined(lmk_getDataType(this, parser, ast))) {
		return;
	}

	//? If this works... we can start pushing forward.
	LmkExpression* expression = ast->value.asExpression;

	//? If this expression is an inline assignment.
	if((expression->op & ASTOp_InlineAssign) == ASTOp_InlineAssign) {
		// Optimize the left hand side.
		lmk_opt_optimizeExpressionUnit(this, parser, expression->lhs);

		// Now... optimize the right hand side.
		lmk_opt_optimizeExpression(this, parser, expression->rhs);

		// Now... it's time to do what is required of us for this assignment tye.
		lmk_opt_optimizeAssignmentExpression(this, parser, expression);
	}

	//? If this is a subscript operation...
	else if(expression->op == ASTOp_SubscriptGet) {
		lmk_opt_optimizeSubscriptGet(this, parser, ast);
	}

	//? if this is a subscript set operation.
	else if(expression->op == ASTOp_SubscriptSet) {
		lmk_opt_optimizeSubscriptSet(this, parser, ast);
	}

	//? If this is a typecast...
	else if(expression->op == ASTOp_Typecast) {
		lmk_opt_optimizeTypecast(this, parser, expression);
	}

	//? This is fair.
	else if(is_undefined(expression->typename)) {
		printf("\nUninitialized expression from %s at [%d, %d] as (%d)\n", ast->source->raw, ast->line, ast->column, expression->op);
	}

	// TODO: Validate that the left and right hand sides are what we expect to see.
}

LmkAst* lmk_opt_optimizeVariableDeclaration(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// If this has a value on the right hand side...
	LmkVariable* var = ast->value.asValue;

	// If this has a default value...
	if(is_not_undefined(var->initialValue)) {
		//? First, optimize the expression.
		lmk_opt_optimizeExpression(this, parser, var->initialValue);

		//* Next, check its data type.
		LmkAst* type = lmk_getDataType(this, parser, var->initialValue);

		//* If the type of the left hand side is not set.
		if(is_not_undefined(var->typeClass)) {
			// TODO: Finish this off.
		}
	}

	// Return it back.
	return ast;
}

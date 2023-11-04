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

static inline boolean lmk_isNumberType(LmkAst* ast) {
	return str_equals_any(ast->id, (char*[]){ "byte", "char", "int32", "int64", "int128", "float32", "float64", "float128", "uint32", "uint64", "uint128"}, 8);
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

static inline boolean lmk_ast_isLogicalOperation(LmkAst* ast) {
	if(ast->type != AST_Expression) {
		return false;
	}

	// Fetch the operation directly
	LmkExpression* op = ast->value.asExpression;

	// Return this fair
	return op->op == ASTOp_ConditionalAnd || op->op == ASTOp_ConditionalOr || op->op == ASTOp_Equals || 
		op->op == ASTOp_NotEquals || op->op == ASTOp_Greater || op->op == ASTOp_Lesser || 
		op->op == ASTOp_GreaterOrEqual || op->op == ASTOp_LesserOrEqual || op->op == ASTOp_InstanceOf || op->op == ASTOp_UnaryIsNull;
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

static inline LmkValueType lmk_opt_getItemValueType(LmkAst* type) {
	if(is_undefined(type)) {
		return 0;
	}

	if(type->resolvedType == AST_TupleType) {
		return ValueType_Tuple;
	}

	else if(type->resolvedType == AST_GenericType) {
		return ValueType_Template;
	}

	else if(type->resolvedType == AST_FunctionalType) {
		return ValueType_Functional;
	}

	else {
		return ValueType_Concrete;
	}
}

static inline boolean lmk_opt_isValidTupleIndex(LmkString* item) {
	if(is_undefined(item)) {
		return false;
	}

	for(int i = 0; i < item->length; i++) {
		if(!isdigit(item->raw[i])) {
			return false;
		}
	}

	return true;
}

static inline void lmk_opt_optimizeIdentifier(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// Get the identifier.
	LmkIdentifier* identifier = ast->value.asIdentifier;

	//? If this is already designated or... this is a valid tuple index...
	if(is_not_undefined(identifier->typeClass) || lmk_opt_isValidTupleIndex(ast->alias)) {
		// Just go back since nothing we do in you is technically allowed.
		return;
	}

	//? Since this is not defined.
	if(is_undefined(identifier->tagged)) {
		__lmkPrintError(ast->source, "An identifier cannot point to a nonexistent variable", ast->line, ast->column, true);
	}

	// Since it points to the right place...
	identifier->type = lmk_getValueType(this, parser, identifier->tagged);
	identifier->typeClass = lmk_getDataType(this, parser, identifier->tagged);
	identifier->typename = is_undefined(identifier->typeClass) ? null : identifier->typeClass->alias;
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
	else if(ast->type == AST_Identifier) {
		lmk_opt_optimizeIdentifier(this, parser, ast);
	}

	//? If this is a function parameter
	else if(ast->type == AST_FunctionArgument) {
		lmk_opt_optimizeExpression(this, parser, ast->value.asArgument);
	}

	//! If this does not make sense in an expression...
	else {
		__lmkPrintError(ast->source, "Unexpected expression.", ast->line, ast->column, true);
	}
}

static inline void lmk_opt_optimizeAssignmentExpression(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	LmkExpression* expr = ast->value.asExpression;

	if(expr->op == ASTOp_InlineAssign) {
		LmkString* lhsType = lmk_getTypename(this, parser, expr->lhs);
		LmkString* rhsType = lmk_getTypename(this, parser, expr->rhs);

		//? If the type on the left hand side is not the type on the right hand side...
		if(!lmk_str_equals(lhsType, rhsType)) {
			char buffer[512];
			snprintf(buffer, 512, "The type on the left hand side '%s' does not match the type on the right hand side '%s'", lmk_str_toCString(lhsType), lmk_str_toCString(rhsType));
			__lmkPrintError(ast->source, buffer, ast->line, ast->column, true);
		}
		return; // We do nothing.
	}
}

static inline void lmk_opt_optimizeTupleDereference(LmkASTOptimizer* this, LmkParser* parser, LmkExpression* ref) {
	LmkAst* lhs = ref->lhs;
	LmkAst* rhs = ref->rhs; 

	// Optimize the left hand side first.
	lmk_opt_optimizeExpression(this, parser, lhs);

	// Let's check the left hand side. The left hand side MUST be set.
	LmkAst* type = lmk_getDataType(this, parser, lhs);

	//? If this does not have any type bound to it yet.
	if(is_undefined(type)) {
		__lmkPrintError(lhs->source, "The left hand side of this object reference does not have a designated type. This might be a compiler error if you see that there is nothing wrong with your code. For further investigation, please send a screenshot of this error and the block of code containing the expression that failed.", lhs->line, lhs->column, true);
	}

	//* Since we know the left hand side works beautifully well now... we can go on.
	if(type->resolvedType != AST_TupleType) {
		char buffer[512];
		snprintf(buffer, 512, "The type on the left hand side is not a valid tuple type. Expected 'tuple(...)' but found '%s'.", lmk_str_toCString(type->alias));
		__lmkPrintError(lhs->source, buffer, lhs->line, lhs->column, true);
	}

	//* If the type on the left hand side is any...
	if(str_equals(type->alias, "std::lmk::base::any")) {
		// You are NOT allowed to 
		__lmkPrintError(lhs->source, "The left hand side of this object reference does not have a designated type. The type \"std::lmk::base::any\" does not suffice as a designated type.", lhs->line, lhs->column, true);
	}

	//? If the right hand side is yet another object reference...
	if(rhs->type == AST_ObjectReference) {
		// TODO| What really matters to us if this is AGAIN an object reference is the value on the left
		// TODO| hand side. Since the value on the left hand side typically would be the identifier of the
		// TODO| index in this tuple we are going to look into.
		LmkAst* item = rhs->value.asExpression->lhs; // Our index into the tuple...

		// If this is not an identifier...
		if(item->type != AST_Identifier) {
			__lmkPrintError(item->source, "I think we have a problem. Yeah, the compiler generated shitty code. A tuple index can ONLY be an identifier. Not this.", item->line, item->column, true);
		}

		// Now, after passing through all of that... we check if this is an invalid tuple identifier.
		if(!lmk_opt_isValidTupleIndex(item->alias)) {
			__lmkPrintError(item->source, "Yeah, this is not a valid tuple dereference.", item->line, item->column, true);
		}

		// Since it is a valid tuple reference, we fetch the index into the tuple we wish to go.
		int index = atoi(item->alias->raw);

		// Let's fetch the type of the child in this index.
		Vec(LmkAst*)* tupleItems = type->value.children;

		//? If this index is out of bounds...
		if(index >= tupleItems->length) {
			char buffer[512];
			snprintf(buffer, 512, "The index '%d' is out of bounds of the tuple type '%s'. The number of children in this tuple type is '%zu'.", index, lmk_str_toCString(type->alias), tupleItems->length);
			__lmkPrintError(lhs->source, buffer, lhs->line, lhs->column, true);
		}

		//* Retrieve the identifier of the item
		LmkIdentifier* itemId = item->value.asIdentifier;

		//* Modify the type information for the item identifier.
		itemId->tagged = null;
		itemId->typeClass = lmk_vec_itemAt(tupleItems, index);
		itemId->type = lmk_opt_getItemValueType(itemId->typeClass);
		itemId->typename = itemId->typeClass->alias;

		//* After everything, optimize this one too.
		lmk_opt_optimizeObjectReference(this, parser, rhs);

		//* When you optimize it... the type of this expression is the type of that one.
		ref->type = rhs->value.asExpression->type;
		ref->typename = rhs->value.asExpression->typename;
		ref->typeClass = rhs->value.asExpression->typeClass;
	}

	//? if this is just a tuple reference...
	else {
		//* In this case out item is the right hand side.
		LmkAst* item = rhs;
		
		// If this is not an identifier...
		if(item->type != AST_Identifier) {
			__lmkPrintError(item->source, "I think we have a problem. Yeah, the compiler generated shitty code. A tuple index can ONLY be an identifier. Not this.", item->line, item->column, true);
		}

		// Now, after passing through all of that... we check if this is an invalid tuple identifier.
		if(!lmk_opt_isValidTupleIndex(item->alias)) {
			__lmkPrintError(item->source, "Yeah, this is not a valid tuple dereference.", item->line, item->column, true);
		}

		// Since it is a valid tuple reference, we fetch the index into the tuple we wish to go.
		int index = atoi(item->alias->raw);

		// Let's fetch the type of the child in this index.
		Vec(LmkAst*)* tupleItems = type->value.children;

		//? If this index is out of bounds...
		if(index >= tupleItems->length) {
			char buffer[512];
			snprintf(buffer, 512, "The index '%d' is out of bounds of the tuple type '%s'. The number of children in this tuple type is '%zu'.", index, lmk_str_toCString(type->alias), tupleItems->length);
			__lmkPrintError(lhs->source, buffer, lhs->line, lhs->column, true);
		}

		//* Retrieve the identifier of the item
		LmkIdentifier* itemId = item->value.asIdentifier;

		//* Modify the type information for the item identifier.
		itemId->tagged = null;
		itemId->typeClass =  lmk_vec_itemAt(tupleItems, index);
		itemId->type = lmk_opt_getItemValueType(itemId->typeClass);
		itemId->typename = itemId->typeClass->alias;

		//* Modify the information for the expression's type.
		ref->typeClass =  itemId->typeClass;
		ref->type = itemId->type;
		ref->typename = itemId->typename;
	}
}

static inline void lmk_opt_optimizeSubscriptGet(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// TODO| In any subscript operation, we are really only checking one thing. That is IF the type of the
	// TODO| expression on the left hand side implements the IndexedCollection<T> base for the given type.
	// TODO| What we actually invoke here is the IndexedCollection<K, V>::this.get(index, value).

	// First, retrieve the expression and its parts
	LmkExpression* expr = ast->value.asExpression;
	LmkAst* lhs = expr->lhs;
	LmkAst* rhs = expr->rhs;

	//* Next, optimize the parts of the expression.
	lmk_opt_optimizeExpression(this, parser, lhs);
	lmk_opt_optimizeExpression(this, parser, rhs);

	//! Free this up.
	lmk_alloc_free(__arena, expr);

	//* Change this to a function call
	ast->type = ast->resolvedType = AST_FunctionCall;
	ast->value.asFunctionCall = lmk_alloc_alloc(__arena, sizeof(LmkFunctionCall));
	LmkFunctionCall* fnCall = ast->value.asFunctionCall;

	//! Now after we have created this subscript get operation... we check to see if our left hand side works.
	
}

static inline void lmk_opt_optimizeSubscriptSet(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// TODO| In any subscript operation, we are really only checking one thing. That is IF the type of the
	// TODO| expression on the left hand side implements the IndexedCollection<K, V> base for the given type.
	// TODO| What we actually invoke here is the IndexedCollection<K, V>::this.set(index, value)

	// First, retrieve the expression and its parts
	LmkExpression* expr = ast->value.asExpression;
	LmkAst* lhs = expr->lhs;
	LmkAst* rhs = expr->rhs;

	//* Next, optimize the right hand side of the expression.
	lmk_opt_optimizeExpression(this, parser, rhs);

	//! Free this up.
	lmk_alloc_free(__arena, expr);

	//* Change this to a function call
	ast->type = ast->resolvedType = AST_FunctionCall;
	ast->value.asFunctionCall = lmk_alloc_alloc(__arena, sizeof(LmkFunctionCall));
	LmkFunctionCall* fnCall = ast->value.asFunctionCall;
}

static inline void lmk_opt_optimizeTypecast(LmkASTOptimizer* this, LmkParser* parser, LmkExpression* expr) {

}

static inline Vec(LmkAst*)* lmk_opt_getChildren(LmkAst* ast) {
	if(ast->type == AST_Namespace) {
		return ast->value.asNamespace->children;
	}

	else if(ast->type == AST_BaseDeclaration) {
		return ast->value.asBase->functions;
	}

	else if(ast->type == AST_ClassDeclaration) {
		return ast->value.asClass->children;
	}

	else if(ast->type == AST_EnumDeclaration) {
		return ast->value.asEnum->children;
	}

	else if(ast->type == AST_AttributeDeclaration) {
		return ast->value.children;
	}

	return null;
}

static inline boolean lmk_opt_notPublic(LmkAst* rhs) {
	return (rhs->scope & ASTScope_Classified) == ASTScope_Classified || (rhs->scope  & ASTScope_Exclusive) == ASTScope_Exclusive;
}

static inline void lmk_opt_inspectObjectContext(LmkASTOptimizer* this, LmkParser* parser, LmkAst* objectRef, LmkAst* ast) {
	// Fetch the context.
	LmkAst* context = objectRef->context;

	// Parent class
	LmkAst* parentClass = lmk_parser_getParentClass(parser, objectRef);
	LmkAst* astType = ast->context;

	// The namespace information
	LmkAst* correctNamespace = lmk_parser_getParentNamespace(parser, ast);
	LmkAst* argumentNamespace = lmk_parser_getParentNamespace(parser, context);

	// First, we test to see if this object is classified and they do NOT come from the same class.
	if(is_undefined(parentClass) || (lmk_opt_notPublic(ast) && !lmk_str_equals(parentClass->alias, astType->alias))) {
		char buffer[512];
		sprintf(buffer, "The class '%s' has no member named '%s'. This might be because the class either contains no such definitions or this member is private. (Pervert 👀)", lmk_str_toCString(ast->context->alias), lmk_str_toCString(ast->id));
		printf("Failed: '%c%c' && ('%s' === '%s')\n",
			(ast->scope & ASTScope_Declared) == ASTScope_Declared ? 'd' : (ast->scope & ASTScope_Internal) == ASTScope_Internal ? 'i' : '?',
			(ast->scope & ASTScope_Public) == ASTScope_Public ? 'p' : (ast->scope & ASTScope_Classified) == ASTScope_Classified ? 'c' : 
			(ast->scope & ASTScope_Exclusive) == ASTScope_Exclusive ? 'e' : '?',
			is_undefined(parentClass) ? "<null>" : lmk_str_toCString(parentClass->alias), is_undefined(astType) ? "<null>" :  lmk_str_toCString(astType->alias)
		);
		__lmkPrintError(objectRef->source, buffer, objectRef->line, objectRef->column, true);
	}

	if((ast->scope & ASTScope_Internal) == ASTScope_Internal &&
		!lmk_str_equals(correctNamespace->alias, argumentNamespace->alias)) {
		char buffer[512];
		sprintf(buffer, "The class '%s' has no static member named '%s'. This might be because the class either contains no such definitions or this member is private. Are you a Pervert 👀?", lmk_str_toCString(ast->context->alias), lmk_str_toCString(ast->id));
		printf("Failed: '%s' && ('%s' === '%s') from '%s'\n",
			(ast->scope & ASTScope_Internal) == ASTScope_Internal ? "true" : "false",
			lmk_str_toCString(correctNamespace->alias), lmk_str_toCString(argumentNamespace->alias), lmk_str_toCString(ast->context->alias)
		);
		__lmkPrintError(objectRef->source, buffer, objectRef->line, objectRef->column, true);
	}
}

static inline LmkAst* lmk_opt_locateFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* context, LmkFunctionId* id) {
	Vec(LmkAst*)* children = lmk_opt_getChildren(context);

	// If this was not found, break.
	if(is_undefined(children)) {
		return null;
	}

	// We do it like this.
	for(int i = 0; i < children->length; i++) {
		// Fetch this child.
		LmkAst* child = lmk_vec_itemAt(children, i);

		// Yeah, then we check this.
		if(child->type == AST_FunctionDeclaration && lmk_str_equals(child->id, id->tag)) {
			// Match this against what we expect.
			LmkAst* ast = lmk_opt_matchPureFunction(this, parser, child, id);

			//? If this is the function we are looking for.
			if(is_not_undefined(ast)) {
				return ast;
			}
		}

		else if(child->type == AST_VariableDeclaration && lmk_str_equals(child->id, id->tag)) {
			// Match this against what we expect.
			LmkAst* ast = lmk_opt_matchVariadicFunction(this, parser, child, id);

			//? If this is the function we are looking for.
			if(is_not_undefined(ast)) {
				return ast;
			}
		}

		else if(child->type == AST_ClassDeclaration && lmk_str_equals(child->id, id->tag)) {
			LmkAst* ast = lmk_opt_matchConstructorFunction(this, parser, child, id);

			//? If this is the function we are looking for.
			if(is_not_undefined(ast)) {
				return ast;
			}
		}
	}

	return null;
}

static inline void lmk_opt_optimizeUnaryExpression(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	LmkExpression* expr = ast->value.asExpression;

	//? If this expression is the unary not operation...
	if(expr->op == ASTOp_Not) {
		// Optimize the left hand side of this expression.
		lmk_opt_optimizeExpression(this, parser, expr->lhs);

		// Let us check to see if this is a boolean or an integer.
		LmkAst* type = lmk_getDataType(this, parser, expr->lhs);

		//? Let us check to see if this is a numeric type...		
		if(lmk_isNumberType(type)) {
			expr->type = ValueType_Concrete;
			expr->typeClass = type;
			expr->typename = type->alias;
		}

		else if(str_equals(type->id, "boolean")) {
			expr->type = ValueType_Concrete;
			expr->typeClass = lmk_parser_getClassDeclaration(parser, ast->context, str_clone("boolean"));
			expr->typename = expr->typeClass->alias;
		}

		else {
			char buffer[512];
			snprintf(buffer, 512, "Unexpected expression on the right hand side of the unary not operator. Expected an expression of type 'std::lmk::base::int32' or 'std::lmk::base::boolean' but got a '%s'.", lmk_str_toCString(type->alias));
			__lmkPrintError(ast->source, buffer, ast->line, ast->column, true);
		}
	}

	else if(expr->op == ASTOp_UnaryIsNull) {
		// Optimize the left hand side of this expression.
		lmk_opt_optimizeExpression(this, parser, expr->lhs);

		// This is fair enough.
		expr->type = ValueType_Concrete;
		expr->typeClass = lmk_parser_getClassDeclaration(parser, ast->context, str_clone("boolean"));
		expr->typename = expr->typeClass->alias;
	}

	else if(expr->op == ASTOp_UnaryNegate) {
		// Optimize the left hand side of this expression.
		lmk_opt_optimizeExpression(this, parser, expr->lhs);

		// Let us check to see if this is a boolean or an integer.
		LmkAst* type = lmk_getDataType(this, parser, expr->lhs);

		//? If this is a numeric type...
		if(lmk_isNumberType(type)) {
			expr->type = ValueType_Concrete;
			expr->typeClass = type;
			expr->typename = type->alias;
		}

		else {
			char buffer[512];
			snprintf(buffer, 512, "Unexpected expression on the right hand side of the unary negate operator. Expected an expression that is a valid numeric type but got a '%s'.", lmk_str_toCString(type->alias));
			__lmkPrintError(ast->source, buffer, ast->line, ast->column, true);
		}
	}

	else {
		__lmkPrintError(ast->source, "Unexpected expression. This expression is not a valid unary expression.", ast->line, ast->column, true);
	}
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

void lmk_opt_optimizeObjectReference(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// There is something particularly strange about how these references actually work in Landmark.
	// This just goes to show that the right structure to use in this place was in fact a linked list.
	LmkExpression* ref = ast->value.asExpression;

	//? If this is a tuple dereference.
	if(ref->op == ASTOp_TupleDereference) {
		lmk_opt_optimizeTupleDereference(this, parser, ref);
		return; // Stop here.
	}

	//? Since this is a classical object reference...
	LmkAst* lhs = ref->lhs;
	LmkAst* rhs = ref->rhs; 

	// Optimize the left hand side first.
	lmk_opt_optimizeExpression(this, parser, lhs);

	// Let's check the left hand side. The left hand side MUST be set.
	LmkAst* type = lmk_getDataType(this, parser, lhs);

	//? If this does not have any type bound to it yet.
	if(is_undefined(type)) {
		__lmkPrintError(lhs->source, "The left hand side of this object reference does not have a designated type. This might be a compiler error if you see that there is nothing wrong with your code. For further investigation, please send a screenshot of this error and the block of code containing the expression that failed.", lhs->line, lhs->column, true);
	}

	//* Since we know the left hand side works beautifully well now... we can go on.
	if(str_equals(type->alias, "std::lmk::base::any")) {
		// You are NOT allowed to 
		__lmkPrintError(lhs->source, "The left hand side of this object reference does not have a designated type. The type \"std::lmk::base::any\" does not suffice as a designated type.", lhs->line, lhs->column, true);
	}

	//? If the right hand side is yet another object reference...
	if(rhs->type == AST_ObjectReference) {
		// Let's look to the left hand side of things first, shall we?
		LmkAst* item = rhs->value.asExpression->lhs; // Property identifier.

		// If this is not an identifier...
		if(item->type != AST_Identifier) {
			__lmkPrintError(item->source, "I think we have a problem. Yeah, the compiler generated shitty code. A tuple index can ONLY be an identifier. Not this.", item->line, item->column, true);
		}

		//* Let us look for the value pointed out by the type on the left hand side.
		LmkAst* found = lmk_ast_getChild(type, item->alias, false);

		//? If we did not find this
		if(is_undefined(found)) {
			char buffer[512];
			snprintf(buffer, 512, "The property '%s' does not exist in the type '%s'", lmk_str_toCString(item->alias), lmk_str_toCString(type->alias));
			__lmkPrintError(rhs->source, buffer, rhs->line, rhs->column, true);
		}

		//! Check if this field CAN be accessed. 
		lmk_opt_inspectObjectContext(this, parser, ast, found);

		//* Else we move the type forward
		found = lmk_getDataType(this, parser, found);

		//* Retrieve the identifier of the property
		LmkIdentifier* propId = item->value.asIdentifier;

		//* Modify the type information for the property identifier.
		propId->tagged = null;
		propId->typeClass = found;
		propId->type = lmk_opt_getItemValueType(propId->typeClass);
		propId->typename = propId->typeClass->alias;

		//* After everything, optimize this one too.
		lmk_opt_optimizeObjectReference(this, parser, rhs);

		//* When you optimize it... the type of this expression is the type of that one.
		ref->type = rhs->value.asExpression->type;
		ref->typename = rhs->value.asExpression->typename;
		ref->typeClass = rhs->value.asExpression->typeClass;
	}

	//? So this is a function call...
	else if(rhs->type == AST_FunctionCall) {
		// First, fix this function call.
		lmk_opt_fixFunctionCall(this, parser, rhs);

		// Second, retrieve this lad.
		LmkFunctionCall* fnCall = rhs->value.asFunctionCall;
		LmkFunctionId* fnId = fnCall->id;

		// This is fair.
		LmkAst* found = lmk_opt_locateFunction(this, parser, type, fnId);

		//? If this was not found...
		if(is_undefined(found) || (found->flags & ASTFlag_Static) == ASTFlag_Static) {
			char buffer[512];
			snprintf(buffer, 512, "There is no method in the context '%s' with the identifier '%s' that matches the signature '%s'", lmk_str_toCString(type->alias), lmk_str_toCString(fnId->tag), lmk_str_toCString(fnId->signature));
			__lmkPrintError(rhs->source, buffer, rhs->line, rhs->column, true);
		}

		//! Check if this field CAN be accessed.
		lmk_opt_inspectObjectContext(this, parser, ast, found);

		//? Since we are good... update the type information here.
		fnCall->returnType = lmk_getDataType(this, parser, found);
		fnCall->typename = fnCall->returnType->alias;

		//* When you optimize it... the type of this expression is the type of that one.
		ref->type = lmk_getValueType(this, parser, found);
		ref->typename = fnCall->typename;
		ref->typeClass = fnCall->returnType;
	}

	//? if this is just a tuple reference...
	else {
		//* In this case out item is the right hand side.
		LmkAst* item = rhs;

		// If this is not an identifier...
		if(item->type != AST_Identifier) {
			__lmkPrintError(item->source, "I think we have a problem. Yeah, the compiler generated shitty code. A tuple index can ONLY be an identifier. Not this.", item->line, item->column, true);
		}

		//* Let us look for the value pointed out by the type on the left hand side.
		LmkAst* found = lmk_ast_getChild(type, item->alias, false);

		//? If we did not find this
		if(is_undefined(found)) {
			char buffer[512];
			snprintf(buffer, 512, "The property '%s' does not exist in the type '%s'", lmk_str_toCString(item->alias), lmk_str_toCString(type->alias));
			__lmkPrintError(rhs->source, buffer, rhs->line, rhs->column, true);
		}

		//! Check if this field CAN be accessed. 
		lmk_opt_inspectObjectContext(this, parser, ast, found);

		// Optimize this expression
		lmk_opt_optimizeVariableDeclaration(this, parser, found);

		//* Else we move the type forward
		found = lmk_getDataType(this, parser, found);

		//* Retrieve the identifier of the property
		LmkIdentifier* propId = item->value.asIdentifier;

		//* Modify the type information for the property identifier.
		propId->tagged = null;
		propId->typeClass = found;
		propId->type = lmk_opt_getItemValueType(propId->typeClass);
		propId->typename = propId->typeClass->alias;

		//* When you optimize it... the type of this expression is the type of that one.
		ref->type = propId->type;
		ref->typename = propId->typename;
		ref->typeClass = propId->typeClass;
	}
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
	// There is something particularly strange about how these references actually work in Landmark.
	// This just goes to show that the right structure to use in this place was in fact a linked list.
	LmkExpression* ref = ast->value.asExpression;

	//? Since this is a classical object reference...
	LmkAst* lhs = ref->lhs;
	LmkAst* rhs = ref->rhs; 

	//* Since we know the left hand side works beautifully well now... we can go on.
	if(str_equals(lhs->alias, "std::lmk::base::any")) {
		// You are NOT allowed to 
		__lmkPrintError(lhs->source, "The left hand side of this static reference does not have a valid type. The type \"std::lmk::base::any\" does not suffice as a designated type.", lhs->line, lhs->column, true);
	}

	//* If the right hand side is yet again another static reference...
	if(rhs->type == AST_StaticReference) {
		// Optimize the static reference FIRST.
		lmk_opt_optimizeStaticReference(this, parser, rhs);
	}

	//* If this is an identifier of a value inside there...
	else if(rhs->type == AST_Identifier) {
		// First, retrieve this lad.
		LmkIdentifier* id = rhs->value.asIdentifier;
		LmkAst* tagged = id->tagged;

		//? If the tagged value is undefined... 
		if(is_undefined(tagged)) {
			__lmkPrintError(rhs->source, "This identifier does not tag any static elements.", rhs->line, rhs->column, true);
		}

		//? Since we are good... update the type information here.
		id->typeClass = lmk_getDataType(this, parser, tagged);
		id->typename = id->typeClass->alias;
		id->type = lmk_getValueType(this, parser, id->typeClass);
	}

	//* If this is a function call...
	else if(rhs->type == AST_FunctionCall) {
		// First, fix this function call.
		lmk_opt_fixFunctionCall(this, parser, rhs);

		// Second, retrieve this lad.
		LmkFunctionCall* fnCall = rhs->value.asFunctionCall;
		LmkFunctionId* fnId = fnCall->id;

		LmkAst* found = lmk_opt_locateFunction(this, parser, lhs, fnId);

		//? If this was not found...
		if(is_undefined(found) || (found->flags & ASTFlag_Static) != ASTFlag_Static) {
			char buffer[512];
			snprintf(buffer, 512, "There is no function in the static context '%s' with the identifier '%s' that matches the signature '%s'", lmk_str_toCString(lhs->alias), lmk_str_toCString(fnId->tag), lmk_str_toCString(fnId->signature));
			__lmkPrintError(rhs->source, buffer, rhs->line, rhs->column, true);
		}

		//? Since we are good... update the type information here.
		fnCall->returnType = lmk_getDataType(this, parser, found);
		fnCall->typename = fnCall->returnType->alias;
	}

	//* We optimize this one for the sake of doing it right.
	else {
		__lmkPrintError(rhs->source, "Unexpected right hand side for a static reference.", rhs->line, rhs->column, true);
	}

	//* Now, the type of our right hand side... is something more like this.
	ref->typeClass = lmk_getDataType(this, parser, rhs);
	ref->typename = is_not_undefined(ref->typeClass) ? ref->typeClass->alias : null;
	ref->type = lmk_opt_getItemValueType(ref->typeClass);
}

void lmk_opt_optimizeExpression(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	//? If this is not an expression but an expression unit...
	if(ast->type != AST_Expression) {
		lmk_opt_optimizeExpressionUnit(this, parser, ast); 
		return; //! Finish here and end.
	}

	//? If this works... we can start pushing forward.
	LmkExpression* expression = ast->value.asExpression;

	if(expression->op == ASTOp_UnaryIsNull || expression->op == ASTOp_UnaryNegate || expression->op == ASTOp_Not) {
		lmk_opt_optimizeUnaryExpression(this, parser, ast);
	}

	//? If the type of this expression is already defined...
	else if(is_not_undefined(lmk_getDataType(this, parser, ast))) {
		return;
	}

	//? If this expression is an inline assignment.
	else if((expression->op & ASTOp_InlineAssign) == ASTOp_InlineAssign) {
		// Optimize the left hand side.
		lmk_opt_optimizeExpressionUnit(this, parser, expression->lhs);

		// Now... optimize the right hand side.
		lmk_opt_optimizeExpression(this, parser, expression->rhs);

		// Now... it's time to do what is required of us for this assignment tye.
		lmk_opt_optimizeAssignmentExpression(this, parser, ast);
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
			// TODO| Check if the declared type of the variable matches what we uncovered on the right hand
			// TODO| side. If it does not, throw a compiler error.

		}

		//? If this is not defined...
		else {
			var->type = lmk_getValueType(this, parser, var->initialValue);
			var->typeClass = lmk_getDataType(this, parser, var->initialValue);
			var->typename = is_not_undefined(var->typeClass) ? var->typeClass->alias : null;
		}
	}

	// Return it back.
	return ast;
}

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

static inline void lmk_reportNullValue(LmkASTOptimizer* this, LmkParser* parser, LmkAst* lhs, LmkAst* rhs) {
	//? If this is not a null literal at all
	if(rhs->type == AST_NullLiteral)
		//* Since all has failed, report this null value.
		__lmkPrintError(lhs->source, "Found 'null' or 'undefined' on one side of an assignment expression that does not represent a nullable type.", lhs->line, lhs->column, true);
}

static inline void lmk_reportInvalidAssignment(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast, LmkAst* lhs, LmkAst* rhs) {
	LmkString* lhsType = lmk_getTypename(this, parser, lhs);
	LmkString* rhsType = lmk_getTypename(this, parser, rhs);

	//? Check if the types on both sides correspond. 
	if(lmk_str_equals(lhsType, rhsType)) {
		return;
	}

	//! If all else fails, report the error.
	char buffer[512];
	snprintf(buffer, 512, "The type on the left hand side '%s' does not match the type on the right hand side '%s'", lmk_str_toCString(lhsType), lmk_str_toCString(rhsType));
	__lmkPrintError(ast->source, buffer, ast->line, ast->column, true);
}

static inline boolean lmk_isVoidType(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	LmkAst* type = lmk_getDataType(this, parser, ast);

	//? If this is undefined... tell them.
	if(is_undefined(type)) {
		return false;
	}

	//? If the type of this thing is the function class declaration...
	if(type->type == AST_ClassDeclaration && str_equals(type->id, "fn")) {
		return true;
	}


	return false;
}

static inline void lmk_failVoidType(LmkAst* ast) {
	__lmkPrintError(ast->source, "The type 'std::lmk::base::fn' is not assignable. This means that no variable or value can be assigned to this given type.", ast->line, ast->column, true);
}

static inline boolean lmk_ast_isLogicalOperation(LmkAst* ast) {
	if(ast->type != AST_Expression) {
		return false;
	}

	// Fetch the operation directly
	LmkExpression* expr = ast->value.asExpression;

	// Return this fair
	return expr->op == ASTOp_ConditionalAnd || expr->op == ASTOp_ConditionalOr || expr->op == ASTOp_Equals || 
		expr->op == ASTOp_NotEquals || expr->op == ASTOp_Greater || expr->op == ASTOp_Lesser || 
		expr->op == ASTOp_GreaterOrEqual || expr->op == ASTOp_LesserOrEqual || expr->op == ASTOp_InstanceOf;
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

static inline void lmk_opt_optimizeValueFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// Throw the initial value to the namespace in question.
	LmkAst* namespace = lmk_parser_getParentNamespace(parser, ast->parent);

	// Optimize the value function as a function
	lmk_opt_optimizeFunction(this, parser, ast);

	// Keep the value function in one side.
	LmkAst* valueFn =  lmk_ast_init(AST_FunctionDeclaration, ast->parent, ast->context, ast->line, ast->column);
	valueFn->id = ast->id;
	valueFn->alias = ast->alias;
	valueFn->attributes = ast->attributes;
	valueFn->flags = ast->flags;
	valueFn->scope = ast->scope;
	valueFn->value.asFunction = ast->value.asFunction;

	// Change the initial value.
	ast->alias = ast->id;
	ast->id = null;
	ast->type = ast->resolvedType = AST_Identifier;
	ast->value.asIdentifier = lmk_alloc_alloc(__arena, sizeof(LmkIdentifier));
	ast->value.asIdentifier->type = ValueType_Functional;
	ast->value.asIdentifier->tagged = valueFn;
	ast->value.asIdentifier->typeClass = lmk_getDataType(this, parser, valueFn);
	ast->value.asIdentifier->typename = ast->value.asIdentifier->typeClass->alias;

	// Add this anonymous function to its parent namespace. So that it gets organized in context correctly.
	lmk_ast_addChild(namespace, valueFn);
}

static inline void lmk_opt_optimizeExpressionUnit(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	//? If this is a value function declaration
	if(ast->type == AST_FunctionDeclaration) {
		lmk_opt_optimizeValueFunction(this, parser, ast);
	}

	//? If this is an object reference.
	else if(ast->type == AST_ObjectReference) {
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
		itemId->tagged = item;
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

static inline boolean lmk_opt_notPublic(LmkAst* rhs) {
	return (rhs->scope & ASTScope_Classified) == ASTScope_Classified || (rhs->scope  & ASTScope_Exclusive) == ASTScope_Exclusive;
}

static inline void lmk_opt_inspectObjectContext(LmkASTOptimizer* this, LmkParser* parser, LmkAst* objectRef, LmkAst* ast) {
	// Fetch the context.
	LmkAst* context = objectRef->parent;

	// Parent class
	LmkAst* parentClass = lmk_parser_getParentClass(parser, objectRef);

	if(is_not_undefined(parentClass)) {
		parentClass = parentClass->value.asClass->original;
	}
	
	LmkAst* astType = ast->parent->value.asClass->original;

	// The namespace information
	LmkAst* correctNamespace = lmk_parser_getParentNamespace(parser, ast);
	LmkAst* argumentNamespace = lmk_parser_getParentNamespace(parser, context);

	// First, we test to see if this object is classified and they do NOT come from the same class.
	if(lmk_opt_notPublic(ast) && (is_undefined(parentClass) || !lmk_str_equals(parentClass->alias, astType->alias))) {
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

static inline void lmk_opt_optimizeSubscriptGet(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// First, retrieve the expression and its parts
	LmkExpression* expr = ast->value.asExpression;
	LmkAst* lhs = expr->lhs;
	LmkAst* rhs = expr->rhs;

	//* Change this to an object reference...
	ast->type = AST_ObjectReference;
	ast->resolvedType = AST_FunctionCall;
	expr->op = ASTOp_ObjectReference;

	//* Next, optimize the parts of the expression.
	lmk_opt_optimizeExpression(this, parser, lhs);
	lmk_opt_optimizeExpression(this, parser, rhs);

	//* The new right hand side of this expression.
	LmkAst* newRhs = lmk_ast_init(AST_FunctionCall, ast->parent, ast->context, ast->line, ast->column);

	//* Change this to a function call
	LmkFunctionCall* fnCall = newRhs->value.asFunctionCall;
	LmkFunctionId* fnId = lmk_alloc_alloc(__arena, sizeof(LmkFunctionId));

	// Update the function ID of this function call.
	fnId->tag = str_clone("get");
	fnId->constructor = false;
	fnId->template = null;
	fnId->params = fnCall->params;

	// This is the ID of the function call.
	fnCall->id = fnId;

	// The new function argument wraps the old one inside of a function argument.
	LmkAst* $_old = rhs;
	rhs = lmk_ast_init(AST_FunctionArgument, ast->parent, ast->context, ast->line, ast->column);
	rhs->value.asArgument = $_old;

	//* Push this to the parameters.
	lmk_vec_push(fnCall->params, rhs);

	// Fix the function call.
	lmk_opt_fixFunctionCall(this, parser, newRhs);

	//* Retrieve the base.
	LmkAst* base = lmk_parser_getClassDeclaration(parser, ast->context, str_clone("IndexedCollection"));

	//? If there is no base to even implement...
	if(is_undefined(base)) {
		__lmkPrintError(lhs->source, "There is no implementation of the IndexedCollection base.", lhs->line, lhs->column, true);
	}

	//! Now after we have created this subscript get operation... we check to see if our left hand side works.
	LmkAst* lhsType = lmk_getDataType(this, parser, lhs);
	LmkAst* rhsType = lmk_getDataType(this, parser, rhs); 

	// This is fine.
	LmkString* search = lmk_str_cloneString(base->alias);

	//? If this is not defined.
	if(is_undefined(lhsType)) {
		__lmkPrintError(lhs->source, "Cannot perform the subscript operation on this expression because the type of the left hand side is unknown.", lhs->line, lhs->column, true);
	}

	//? If the type of the right hand side is not defined.
	if(is_undefined(rhsType)) {
		__lmkPrintError(rhs->source, "Cannot perform the subscript operation on this expression because the type of the index is unknown.", rhs->line, rhs->column, true);
	}

	//? This is fine.
	lmk_str_push_char(search, '<');
	lmk_str_pushString(search, rhsType->alias);
	lmk_str_push_char(search, '>');

	//? If this does not implement the right class for this...
	if(!lmk_parser_classImplements(lhsType, search)) {
		char buffer[512];
		snprintf(buffer, 512, "Cannot perform the subscript operation on this expression because the type '%s' does not implement '%s'", lmk_str_toCString(lhsType->alias), lmk_str_toCString(search));
		__lmkPrintError(lhs->source, buffer, lhs->line, lhs->column, true);
	}

	//? Since we know it implements the base in question, we find the function in question. It should be get(rhsType)
	LmkAst* found = lmk_opt_locateFunction(this, parser, lhsType, fnId);

	//? If we did not find the right method...
	if(is_undefined(found)) {
		char buffer[512];
		snprintf(buffer, 512, "There is no method in the context '%s' with the identifier '%s' that matches the signature '%s'", lmk_str_toCString(lhsType->alias), lmk_str_toCString(fnId->tag), lmk_str_toCString(fnId->signature));
		__lmkPrintError(rhs->source, buffer, rhs->line, rhs->column, true);
	}

	//? Since we are good... update the type information here.
	fnCall->returnType = lmk_getDataType(this, parser, found);
	fnCall->typename = fnCall->returnType->alias;
	fnCall->parent = found;

	//* When you optimize it... the type of this expression is the type of that one.
	expr->type = lmk_getValueType(this, parser, found);
	expr->typename = fnCall->typename;
	expr->typeClass = fnCall->returnType;
	expr->rhs = newRhs;
}

static inline void lmk_opt_optimizeSubscriptSet(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// First, retrieve the expression and its parts
	LmkExpression* expr = ast->value.asExpression;
	LmkAst* get = expr->lhs;
	LmkAst* value = expr->rhs;

	//* Get the left hand side 
	if(get->type != AST_Expression || (get->value.asExpression->op != ASTOp_SubscriptGet)) {
		__lmkPrintError(get->source, "Unexpected left hand side of a [=] expression", get->line, get->column, true);
	}

	//* Change this to an object reference...
	ast->type = AST_ObjectReference;
	ast->resolvedType = AST_FunctionCall;
	expr->op = ASTOp_ObjectReference;

	// Retrieve the value and index from the left hand side Subscript Get Expression.
	LmkAst* lhs = get->value.asExpression->lhs;
	LmkAst* index = get->value.asExpression->rhs;

	//* Next, optimize everything that requires optimization
	lmk_opt_optimizeExpression(this, parser, lhs);
	lmk_opt_optimizeExpression(this, parser, index);
	lmk_opt_optimizeExpression(this, parser, value);

	//* The new right hand side of this expression.
	LmkAst* newRhs = lmk_ast_init(AST_FunctionCall, ast->parent, ast->context, ast->line, ast->column);

	//* Change this to a function call
	LmkFunctionCall* fnCall = newRhs->value.asFunctionCall;
	LmkFunctionId* fnId = lmk_alloc_alloc(__arena, sizeof(LmkFunctionId));

	// Update the function ID of this function call.
	fnId->tag = str_clone("set");
	fnId->constructor = false;
	fnId->template = null;
	fnId->params = fnCall->params;

	// This is the ID of the function call.
	fnCall->id = fnId;

	// The new function argument wraps the old one inside of a function argument.
	LmkAst* $_old = index;
	index = lmk_ast_init(AST_FunctionArgument, ast->parent, ast->context, ast->line, ast->column);
	index->value.asArgument = $_old;

	// The new function argument wraps the old one inside of a function argument.
	$_old = value;
	value = lmk_ast_init(AST_FunctionArgument, ast->parent, ast->context, ast->line, ast->column);
	value->value.asArgument = $_old;

	//* Push this to the parameters.
	lmk_vec_push(fnCall->params, index);
	lmk_vec_push(fnCall->params, value);

	// Fix the function call.
	lmk_opt_fixFunctionCall(this, parser, newRhs);

	//* Retrieve the base.
	LmkAst* base = lmk_parser_getClassDeclaration(parser, ast->context, str_clone("IndexedCollection"));

	//? If there is no base to even implement...
	if(is_undefined(base)) {
		__lmkPrintError(get->source, "There is no implementation of the IndexedCollection base.", get->line, get->column, true);
	}

	//! Now after we have created this subscript get operation... we check to see if our left hand side works.
	LmkAst* lhsType = lmk_getDataType(this, parser, lhs);
	LmkAst* indexType = lmk_getDataType(this, parser, index);

	// This is fine.
	LmkString* search = lmk_str_cloneString(base->alias);

	//? If this is not defined.
	if(is_undefined(lhsType)) {
		__lmkPrintError(get->source, "Cannot perform the subscript operation on this expression because the type of the left hand side is unknown.", get->line, get->column, true);
	}

	//? If the type of the right hand side is not defined.
	if(is_undefined(indexType)) {
		__lmkPrintError(value->source, "Cannot perform the subscript operation on this expression because the type of the index is unknown.", value->line, value->column, true);
	}

	//? This is fine.
	lmk_str_push_char(search, '<');
	lmk_str_pushString(search, indexType->alias);
	lmk_str_push_char(search, '>');

	//? If this does not implement the right class for this...
	if(!lmk_parser_classImplements(lhsType, search)) {
		char buffer[512];
		snprintf(buffer, 512, "Cannot perform the subscript operation on this expression because the type '%s' does not implement '%s'", lmk_str_toCString(lhsType->alias), lmk_str_toCString(search));
		__lmkPrintError(get->source, buffer, get->line, get->column, true);
	}

	//? Since we know it implements the base in question, we find the function in question. It should be get(rhsType)
	LmkAst* found = lmk_opt_locateFunction(this, parser, lhsType, fnId);

	//? If we did not find the right method...
	if(is_undefined(found)) {
		char buffer[512];
		snprintf(buffer, 512, "There is no method in the context '%s' with the identifier '%s' that matches the signature '%s'", lmk_str_toCString(lhsType->alias), lmk_str_toCString(fnId->tag), lmk_str_toCString(fnId->signature));
		__lmkPrintError(value->source, buffer, value->line, value->column, true);
	}

	//? Since we are good... update the type information here.
	fnCall->returnType = lmk_getDataType(this, parser, found);
	fnCall->typename = fnCall->returnType->alias;
	fnCall->parent = found;

	//* When you optimize it... the type of this expression is the type of that one.
	expr->type = lmk_getValueType(this, parser, found);
	expr->typename = fnCall->typename;
	expr->typeClass = fnCall->returnType;
	expr->rhs = newRhs;
	expr->lhs = lhs;
}

static inline boolean lmk_isCompatibleTypecast(LmkASTOptimizer* this, LmkParser* parser, LmkExpression* expr) {
	LmkAst* ast  = expr->lhs;
	LmkAst* type = expr->rhs;
	LmkAst* astDataType = lmk_getDataType(this, parser, ast);

	//! If this is a functional type...
	if(type->type == AST_FunctionalType)
		return false;

	// You are not allowed to cast.
	if(str_equals(lmk_getTypename(this, parser, ast), "std::lmk::base::Nullable"))
		return false;

	//? First, we check for number types.
	if(lmk_isNumberType(astDataType) && lmk_isNumberType(type)) {
		return true;
	}

	//? Second, the strange condition with 'any' type.
	if(str_equals(astDataType->alias, "std::lmk::base::any") || str_equals(type->alias, "std::lmk::base::any")) {
		return true;
	}

	//? If these are the same data type...
	if(lmk_str_equals(astDataType->alias, type->alias))
		return true; // Then this is a valid type cast.

	//? Third, check if this is from the reference type.
	if((astDataType->type == AST_ClassDeclaration && str_equals(astDataType->value.asClass->original->id, "Ref")) || (type->type == AST_ClassDeclaration && str_equals(type->value.asClass->original->id, "Ref"))) {
		return true;
	}

	//! If this is not a class declaration... it's impossible to move forward.
	if(astDataType->type != AST_ClassDeclaration || type->type != AST_ClassDeclaration) {
		return false;
	}

	// //? Third, check for generic downcasting (from the base generic model to a substituted type).		
	// if(astDataType == type->value.asClass->original) {
	// 	//* Generic down-casting is detected when the type of the expression is discovered to be the generic base
	// 	//* of the type on the right hand side.
	// 	return true;
	// }

	// //? Fourth, check for generic up-casting (from a derived generic substitution to the base model)
	// if(astDataType->type == AST_ClassDeclaration && astDataType->value.asClass->original == type) {
	// 	//* Generic up-casting is detected when the type of the expression is discovered to be a substitution of 
	// 	//* the parent type on the right hand side.
	// 	return true;
	// }

	//? Fifth, check for the implementation of the To<?> base.
	LmkString* alias = lmk_str_init(null, true);
	lmk_str_push(alias, "std::lmk::base::From<");
	lmk_str_pushString(alias, astDataType->alias);
	lmk_str_push_char(alias, '>');

	// This is fair.	
	if(lmk_parser_classImplements(type, alias))
		return true;

	//! Then it is not a compatible typecast.
	return false;
}

static inline void lmk_opt_optimizeTypecast(LmkASTOptimizer* this, LmkParser* parser, LmkExpression* expr) {
	LmkAst* value = expr->lhs;
	LmkAst* type = expr->rhs;

	//? First, optimize the left hand side.
	lmk_opt_optimizeExpression(this, parser, value);

	//* Get the value type.
	LmkString* valueType = lmk_getTypename(this, parser, value);

	//? If this is not a compatible typecast
	if(!lmk_isCompatibleTypecast(this, parser, expr)) {
		char buffer[512];
		snprintf(
			buffer, 512, "Invalid type cast. The type on the left hand side '%s' cannot be transformed to the type '%s' on the right hand side. Worth noting, it is not allowed to cast to functional types. Consider implementing the `From<%s>` for the type '%s'.",
			valueType->raw,
			type->alias->raw,
			valueType->raw,
			type->alias->raw
		);
		__lmkPrintError(value->source, buffer, value->line, value->column, true);
	}
}

static inline void lmk_opt_optimizeInstanceOf(LmkASTOptimizer* this, LmkParser* parser, LmkExpression* expr) {
	LmkAst* value = expr->lhs;
	LmkAst* type = expr->rhs;

	//? If this is not an identifier.
	if(value->resolvedType != AST_Identifier) {
		__lmkPrintError(value->source, "The left hand side of a type comparison operation must resolve  be an identifer.", value->line, value->column, true);
	}

	//? First, optimize the left hand side.
	lmk_opt_optimizeExpression(this, parser, value);

	//* Get the value type.
	LmkAst* valueType = lmk_getDataType(this, parser, value);

	//? If this is not a compatible typecast
	if(lmk_isNumberType(valueType) || lmk_isNumberType(type)) {
		char buffer[512];
		snprintf(
			buffer, 512, "Invalid type comparison. The type on the left hand side '%s' or the type on the right hand side '%s' cannot be compared. It is not possible to compare reference or number types.",
			lmk_str_toCString(valueType->alias),
			lmk_str_toCString(type->alias)
		);
		__lmkPrintError(value->source, buffer, value->line, value->column, true);
	}

	// This is a boolean expression.
	expr->type = ValueType_Concrete;
	expr->typeClass = lmk_parser_getClassDeclaration(parser, value->context, str_clone("boolean"));
	expr->typename = expr->typeClass->alias;
}

static inline boolean lmk_isNumberComparison(LmkExpression* expr) {
	return expr->op == ASTOp_Greater || expr->op == ASTOp_GreaterOrEqual || expr->op == ASTOp_Lesser
		|| expr->op == ASTOp_LesserOrEqual;
}

static inline boolean lmk_isConditionalComparison(LmkExpression* expr) {
	return expr->op == ASTOp_ConditionalAnd || expr->op == ASTOp_ConditionalOr;
}

static inline void lmk_opt_validateLogicalExpression(LmkASTOptimizer* this, LmkParser* parser, LmkExpression* expr) {
	// Retrieve both sides.
	LmkAst* lhs = expr->lhs;
	LmkAst* rhs = expr->rhs;

	// Retrieve the types on both sides.
	LmkAst* lhsType = lmk_getDataType(this, parser, lhs);
	LmkAst* rhsType = lmk_getDataType(this, parser, rhs);

	//? If the both of 'em ain't number types.
	if(lmk_isNumberComparison(expr)) {
		//? If the two ends are not number types.
		if(!(lmk_isNumberType(lhsType) && lmk_isNumberType(rhsType)))
			__lmkPrintError(lhs->source, "Unable to compare the operands because the left and the right hand sides are not mathematical types.", lhs->line, lhs->column, true);

		// We have nothing more to do here so we should return at this point.
		return;
	}

	//? If this is a conditional comparison...
	if(lmk_isConditionalComparison(expr)) {
		if(!(str_equals(lhsType->alias, "std::lmk::base::boolean") && str_equals(rhsType->alias, "std::lmk::base::boolean"))) {
			/*printf(
				"LHS Type: %s\nRHS Type: %s\nOp Code: %d\nLHS: %s\nRHS: %s\n",
				lmk_str_toCString(lhsType->alias),
				lmk_str_toCString(rhsType->alias),
				expr->op,
				lmk_str_toCString(lhs->alias),
				lmk_str_toCString(rhs->alias)
			);*/
			__lmkPrintError(lhs->source, "The left and right hand sides do not evaluate to be of the boolean type. Therefore, this statement is invalid.", lhs->line, lhs->column, true);
		}
		return;
	}
}

static inline void lmk_opt_validateMathExpression(LmkASTOptimizer* this, LmkParser* parser, LmkAst* lhs, LmkAst* rhs) {
	// Retrieve the types on both sides.
	LmkAst* lhsType = lmk_getDataType(this, parser, lhs);
	LmkAst* rhsType = lmk_getDataType(this, parser, rhs);

	// If the both of 'em ain't number types.
	if(!(lmk_isNumberType(lhsType) && lmk_isNumberType(rhsType))) {
		__lmkPrintError(lhs->source, "Invalid operation because the left hand side and the right hand side are not mathematical types.", lhs->line, lhs->column, true);
	}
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

	else if(expr->op == ASTOp_SizeOf || expr->op == ASTOp_TypeOf) {
		expr->type = ValueType_Concrete;
		expr->typeClass = lmk_parser_getClassDeclaration(parser, ast->context, str_clone("int32"));
		expr->typename = expr->typeClass->alias;
	}

	else if(expr->op == ASTOp_Typename) {
		expr->type = ValueType_Concrete;
		expr->typeClass = lmk_parser_getClassDeclaration(parser, ast->context, str_clone("string"));
		expr->typename = expr->typeClass->alias;
	}

	else {
		__lmkPrintError(ast->source, "Unexpected expression. This expression is not a valid unary expression.", ast->line, ast->column, true);
	}
}

static inline void lmk_opt_optimizeAssignmentExpression(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	LmkExpression* expr = ast->value.asExpression;
	LmkAst* lhs = expr->lhs;
	LmkAst* rhs = expr->rhs;

	if(expr->op == ASTOp_InlineAssign) {
		//? If any of these expressions should fail...
		if(lmk_isVoidType(this, parser, lhs)) {
			lmk_failVoidType(lhs);
		}

		if(lmk_isVoidType(this, parser, rhs)) {
			lmk_failVoidType(rhs);
		}

		//! Be sure to report for incorrect null value assignments
		if(rhs->type == AST_NullLiteral) {
			lmk_reportNullValue(this, parser, lhs, rhs);
		}

		//? If the type on the left hand side is not the type on the right hand side...
		else {
			lmk_reportInvalidAssignment(this, parser, ast, lhs, rhs);
		}

		// Break
		return;
	}

	//* Since this is something else, optimize the parts of the expression.
	lmk_opt_optimizeExpression(this, parser, lhs);
	lmk_opt_optimizeExpression(this, parser, rhs);

	//? If any of these expressions should fail...
	if(lmk_isVoidType(this, parser, lhs)) {
		lmk_failVoidType(lhs);
	}

	if(lmk_isVoidType(this, parser, rhs)) {
		lmk_failVoidType(rhs);
	}

	//! Be sure to report for incorrect null value assignments
	lmk_reportNullValue(this, parser, lhs, rhs);

	//* The new right hand side of this expression.
	LmkAst* newRhs = lmk_ast_init(AST_FunctionCall, ast->parent, ast->context, ast->line, ast->column);

	//* Change this to a function call
	LmkFunctionCall* fnCall = newRhs->value.asFunctionCall;
	LmkFunctionId* fnId = lmk_alloc_alloc(__arena, sizeof(LmkFunctionId));

	// Now it is time to help with the assignment function...
	if(expr->op == ASTOp_AssignAdd) {
		fnId->tag = str_clone("assignAdd");
	}

	else if(expr->op == ASTOp_AssignConstruct) {
		fnId->tag = str_clone("assignInline");
	}

	else if(expr->op == ASTOp_AssignDivide) {
		fnId->tag = str_clone("assignDivide");
	}
	
	else if(expr->op == ASTOp_AssignMultiply) {
		fnId->tag = str_clone("assignMultiply");
	}
	
	else if(expr->op == ASTOp_AssignRemainder) {
		fnId->tag = str_clone("assignRemainder");
	}

	else if(expr->op == ASTOp_AssignSubtract) {
		fnId->tag = str_clone("assignSubtract");
	}
	
	else {
		__lmkPrintError(ast->source, "Unsupported operator override by this version of the Landmark compiler", ast->line, ast->column, true);
	}

	// Update the function ID of this function call.
	fnId->constructor = false;
	fnId->template = null;
	fnId->params = fnCall->params;

	// This is the ID of the function call.
	fnCall->id = fnId;

	// The new function argument wraps the old one inside of a function argument.
	LmkAst* $_old = rhs;
	rhs = lmk_ast_init(AST_FunctionArgument, ast->parent, ast->context, ast->line, ast->column);
	rhs->value.asArgument = $_old;

	//* Push this to the parameters.
	lmk_vec_push(fnCall->params, rhs);

	// Fix the function call.
	lmk_opt_fixFunctionCall(this, parser, newRhs);

	//* Retrieve the base.
	LmkAst* base = lmk_parser_getClassDeclaration(parser, ast->context, str_clone("Assignable"));

	//? If there is no base to even implement...
	if(is_undefined(base)) {
		__lmkPrintError(lhs->source, "There is no implementation of the Assignable base.", lhs->line, lhs->column, true);
	}

	//! Now after we have created this subscript get operation... we check to see if our left hand side works.
	LmkAst* lhsType = lmk_getDataType(this, parser, lhs);
	LmkAst* rhsType = lmk_getDataType(this, parser, rhs); 

	// This is fine.
	LmkString* search = lmk_str_cloneString(base->alias);

	//? If this is not defined.
	if(is_undefined(lhsType)) {
		__lmkPrintError(lhs->source, "Cannot perform the overridable assignment operation on this expression because the type of the left hand side is unknown.", lhs->line, lhs->column, true);
	}

	//? If the type of the right hand side is not defined.
	if(is_undefined(rhsType)) {
		__lmkPrintError(rhs->source, "Cannot perform the overridable assignment operation on this expression because the type of the index is unknown.", rhs->line, rhs->column, true);
	}

	//? This is fine.
	lmk_str_push_char(search, '<');
	lmk_str_pushString(search, rhsType->alias);
	lmk_str_push_char(search, '>');

	//? If this does not implement the right class for this...
	if(!lmk_parser_classImplements(lhsType, search)) {
		char buffer[512];
		snprintf(buffer, 512, "Cannot perform the overridable assignment operation on this expression because the type '%s' does not implement '%s'", lmk_str_toCString(lhsType->alias), lmk_str_toCString(search));
		__lmkPrintError(lhs->source, buffer, lhs->line, lhs->column, true);
	}

	//? Since we know it implements the base in question, we find the function in question. It should be get(rhsType)
	LmkAst* found = lmk_opt_locateFunction(this, parser, lhsType, fnId);

	//? If we did not find the right method...
	if(is_undefined(found)) {
		char buffer[512];
		snprintf(buffer, 512, "There is no method in the context '%s' with the identifier '%s' that matches the signature '%s'", lmk_str_toCString(lhsType->alias), lmk_str_toCString(fnId->tag), lmk_str_toCString(fnId->signature));
		__lmkPrintError(rhs->source, buffer, rhs->line, rhs->column, true);
	}

	//? Since we are good... update the type information here.
	fnCall->returnType = lmk_getDataType(this, parser, found);
	fnCall->typename = fnCall->returnType->alias;
	fnCall->parent = found;

	//* When you optimize it... the type of this expression is the type of that one.
	expr->type = lmk_getValueType(this, parser, found);
	expr->typename = fnCall->typename;
	expr->typeClass = fnCall->returnType;
	expr->rhs = newRhs;

	//* Update the type information finally.
	expr->op = ASTOp_ObjectReference;
	ast->type = AST_ObjectReference;
	ast->resolvedType = AST_FunctionCall;
}

static inline void lmk_opt_optimizeAsync(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {	
	// This is fair enough.
	LmkAst* function = ast->value.asExpression->lhs;
	LmkExpression* expr = ast->value.asExpression;

	// Let's optimize the expression first...
	lmk_opt_optimizeExpression(this, parser, function);

	// Next, get the data type.
	LmkAst* type = lmk_getDataType(this, parser, function);

	//? If we do not know the type of this expression.
	if(is_undefined(type)) {
		__lmkPrintError(ast->source, "Unable to identify the type of this expression. Failed to build an async expression.", ast->line, ast->column, true);
	}

	// Next, we retrieve the typename
	LmkString* typename = type->alias;

	//* Retrieve the base.
	LmkAst* runnable = lmk_parser_getClassDeclaration(parser, ast->context, str_clone("IndexedCollection"));

	//? If there is no base to even implement...
	if(is_undefined(runnable)) {
		__lmkPrintError(ast->source, "There is no implementation of the Runnable base to handle this expression.", ast->line, ast->column, true);
	}

	//? If this is a void function...
	if(str_equals(typename, "std::lmk::base::fn")) {

		// This is fine.
		expr->type = ValueType_Concrete;
		expr->typeClass = runnable;
		expr->typename = runnable->alias;
		return;
	}

	//* Create the template and correct the information in it.
	LmkTemplate* template = lmk_template_init();
	lmk_str_push_char(template->value, '<');
	lmk_str_pushString(template->value, typename);
	lmk_str_push_char(template->value, '>');

	//* Build the type ID of this AST.
	LmkString* typeId = lmk_str_init("Runnable", true);
	lmk_str_pushString(typeId, template->value);

	//? Try to look for this.
	LmkAst* found = lmk_parser_getSymbol(parser, ast->context, typeId);

	//? If we have not found this.
	if(is_undefined(found)) {
		found = lmk_parser_substituteTypeTemplate(parser, ast->context, runnable, template);
	}

	//? If this is the way things are...
	expr->type = ValueType_Concrete;
	expr->typeClass = found;
	expr->typename = found->alias;
}

static inline void lmk_opt_optimizeAsyncVoid(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// This is fair enough.
	LmkAst* function = ast->value.asExpression->lhs;
	LmkExpression* expr = ast->value.asExpression;

	// Let's optimize the expression first...
	lmk_opt_optimizeExpression(this, parser, function);

	// Next, we retrieve the typename
	LmkString* typename = lmk_getTypename(this, parser, function);
	LmkAst* type = lmk_getDataType(this, parser, function);

	//? If this is not a void function...
	if(!str_equals(typename, "std::lmk::base::fn")) {
		char buffer[512];
		snprintf(buffer, 512, "Unexpected return type for an independent thread (an 'async*' function call). Expected to see 'std::lmk::base::fn' but got '%s'", lmk_str_toCString(typename));
		__lmkPrintError(function->source, buffer, function->line, function->column, true);
	}

	// This is fine.
	expr->type = ValueType_Concrete;
	expr->typeClass = type;
	expr->typename = typename; 	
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

	// This is fine.
	if(lhs->type == AST_Identifier) {
		LmkAst* tagged = lhs->value.asIdentifier->tagged;

		if(
			(is_undefined(tagged) && ref->op != ASTOp_TupleDereference) || tagged->type == AST_ClassDeclaration ||
			tagged->type == AST_AttributeDeclaration || tagged->type == AST_BaseDeclaration || 
			tagged->type == AST_EnumDeclaration || tagged->type == AST_FunctionalType ||
			tagged->type == AST_TupleType 
		) {
			__lmkPrintError(lhs->source, "Unexpected left hand side value. Found a value that denotes a type. Perhaps instead of the '.' operator, you meant to use the '::' operator here.", lhs->line, lhs->column, true);
		}
	}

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
		LmkAst* prop = found;
		found = lmk_getDataType(this, parser, found);

		//* Retrieve the identifier of the property
		LmkIdentifier* propId = item->value.asIdentifier;

		//* Modify the type information for the property identifier.
		propId->tagged = prop;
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

		//? Update the parent.
		fnCall->parent = found;

		//? Since we are good... update the type information here.
		if(found->type == AST_VariableDeclaration || (found->scope & ASTScope_Local) == ASTScope_Local) {
			LmkAst* fnTypeAst = found->value.asValue->typeClass;
			LmkFunctionalType* fnType = fnTypeAst->value.asFunctionalType;
			
			// Assign the right type information.
			fnCall->returnType = fnType->returnType;
			fnCall->typename = fnType->typename;
		}

		else {
			fnCall->returnType = found->value.asFunction->returnType;
			fnCall->typename = fnCall->returnType->alias;
		}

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
		LmkAst* prop = found;
		found = lmk_getDataType(this, parser, found);

		//* Retrieve the identifier of the property
		LmkIdentifier* propId = item->value.asIdentifier;

		//* Modify the type information for the property identifier.
		propId->tagged = prop;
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

		//? Update the parent.
		fnCall->parent = found;

		//? Since we are good... update the type information here.
		if(found->type == AST_VariableDeclaration || (found->scope & ASTScope_Local) == ASTScope_Local) {
			LmkAst* fnTypeAst = found->value.asValue->typeClass;
			LmkFunctionalType* fnType = fnTypeAst->value.asFunctionalType;
			
			// Assign the right type information.
			fnCall->returnType = fnType->returnType;
			fnCall->typename = fnType->typename;
		}

		else {
			fnCall->returnType = found->value.asFunction->returnType;
			fnCall->typename = fnCall->returnType->alias;
		}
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
	//? If there is nothing to validate... 
	if(is_undefined(ast)) {
		return;
	}

	//? If this is not an expression but an expression unit...
	if(ast->type != AST_Expression) {
		lmk_opt_optimizeExpressionUnit(this, parser, ast); 
		return; //! Finish here and end.
	}

	//? If this works... we can start pushing forward.
	LmkExpression* expression = ast->value.asExpression;

	//? If this is something else...
	if(	
		expression->op == ASTOp_UnaryNegate || expression->op == ASTOp_Not || expression->op == ASTOp_SizeOf || 
		expression->op == ASTOp_TypeOf || expression->op == ASTOp_Typename
	) {
		lmk_opt_optimizeUnaryExpression(this, parser, ast);
	}

	//? If this is a typecast...
	else if(expression->op == ASTOp_Typecast) {
		lmk_opt_optimizeTypecast(this, parser, expression);
	}

	else if(expression->op == ASTOp_InstanceOf) {
		lmk_opt_optimizeInstanceOf(this, parser, expression);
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

	//? If this is an async expression.
	else if(expression->op == ASTOp_Async) {
		lmk_opt_optimizeAsync(this, parser, ast);
	}

	//? Else if this is an async* expression
	else if(expression->op == ASTOp_AsyncVoid) {
		lmk_opt_optimizeAsyncVoid(this, parser, ast);
	}

	//? If this is a mathematical expression 
	else {
		// Optimize both sides of this expression.
		lmk_opt_optimizeExpression(this, parser, expression->lhs);
		lmk_opt_optimizeExpression(this, parser, expression->rhs);

		//? If any side is an expression that cannot be assigned.
		if(lmk_isVoidType(this, parser, expression->lhs)) {
			lmk_failVoidType(expression->lhs);
		}

		if(lmk_isVoidType(this, parser, expression->rhs)) {
			lmk_failVoidType(expression->rhs);
		}

		//? if this is a logical operation..
		if(lmk_ast_isLogicalOperation(ast)) {
			lmk_opt_validateLogicalExpression(this, parser, expression);

			// If this did not fail... then this is now a boolean.			
			expression->typeClass = lmk_parser_getClassDeclaration(parser, ast->context, str_clone("boolean"));
			expression->typename = expression->typeClass->alias;
			expression->type = ValueType_Concrete;
		}

		//? If this is a mathematical operation...
		else {
			lmk_opt_validateMathExpression(this, parser, expression->lhs, expression->rhs);

			// If this did not fail... then this is now an integer.
			expression->typeClass = lmk_parser_getClassDeclaration(parser, ast->context, str_clone("int32"));
			expression->typename = expression->typeClass->alias;
			expression->type = ValueType_Concrete;
		}
	}
}

LmkAst* lmk_opt_optimizeVariableDeclaration(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// If this has a value on the right hand side...
	LmkVariable* var = ast->value.asValue;

	// If this has a default value...
	if(is_not_undefined(var->initialValue)) {
		//? First, if this is not a function declaration, optimize the expression.
		if(var->initialValue->type != AST_FunctionDeclaration) {
			lmk_opt_optimizeExpression(this, parser, var->initialValue);
		}

		//* If the type of the left hand side is not set.
		if(is_not_undefined(var->typeClass)) {
			//! Be sure to report for incorrect null value assignments
			if(var->initialValue->type == AST_NullLiteral) {
				lmk_reportNullValue(this, parser, ast, var->initialValue);
			}

			//? If the type on the left hand side is not the type on the right hand side...
			else {
				lmk_reportInvalidAssignment(this, parser, ast, ast, var->initialValue);
			}
		}

		//? If this is not defined...
		else {
			var->type = lmk_getValueType(this, parser, var->initialValue);
			var->typeClass = lmk_getDataType(this, parser, var->initialValue);
			var->typename = is_not_undefined(var->typeClass) ? var->typeClass->alias : null;
		}

		//? Last, if this is a function declaration, optimize the expression.
		if(var->initialValue->type == AST_FunctionDeclaration) {
			lmk_opt_optimizeValueFunction(this, parser, var->initialValue);
		}
	}

	// Return it back.
	return ast;
}

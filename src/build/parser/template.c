#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>

static LmkAst* lmk_template_substitute(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute);

static LmkAst* lmk_genericType_substitute(LmkParser* this, LmkAst* context, LmkAst* type, LmkAst* generic, LmkAst* substitute);

static LmkAst* lmk_groupType_substitute(LmkParser* this, LmkAst* context, LmkAst* type, LmkAst* generic, LmkAst* substitute);

static inline LmkAst* lmk_ast_copy(LmkAst* this) {
	LmkAst* ast = lmk_alloc_alloc(__arena, sizeof(LmkAst));
	ast->type = this->type;
	ast->resolvedType = this->resolvedType;
	ast->line = this->line;
	ast->emitted = this->emitted;
	ast->column = this->column;
	ast->source = this->source;
	ast->symbolType = this->symbolType;
	ast->context = this->context;
	ast->parent = this->parent;
	ast->id = lmk_str_cloneString(this->id);
	ast->attributes = this->attributes;
	ast->flags = this->flags;
	ast->scope = this->scope;
	ast->alias = lmk_str_cloneString(this->alias);

	switch(this->type) {
		case AST_VariableDeclaration: {
			ast->value.asValue = lmk_alloc_alloc(__arena, sizeof(LmkVariable));
			ast->value.asValue->type = this->value.asValue->type;
			ast->value.asValue->location = this->value.asValue->location;
			ast->value.asValue->typeClass = this->value.asValue->typeClass;
			ast->value.asValue->initialValue = this->value.asValue->initialValue;
			ast->value.asValue->locker = null; // No value is assigned to the locker yet.
			ast->value.asValue->typename = lmk_str_cloneString(this->value.asValue->typename);
		}	break;

		case AST_FunctionCall: {
			ast->value.asFunctionCall = lmk_alloc_alloc(__arena, sizeof(LmkFunctionCall));
			ast->value.asFunctionCall->params = lmk_vec_init(TypePointer);
			ast->value.asFunctionCall->parent = this->value.asFunctionCall->parent;
			ast->value.asFunctionCall->returnType = this->value.asFunctionCall->returnType;
			ast->value.asFunctionCall->template = this->value.asFunctionCall->template;
			ast->value.asFunctionCall->typename = ast->value.asFunctionCall->typename;

			// Now for the function ID.			
			ast->value.asFunctionCall->id = lmk_alloc_alloc(__arena, sizeof(LmkFunctionId));
			ast->value.asFunctionCall->id->constructor = this->value.asFunctionCall->id->constructor;
			ast->value.asFunctionCall->id->params = ast->value.asFunctionCall->params;
			ast->value.asFunctionCall->id->signature = lmk_str_cloneString(this->value.asFunctionCall->id->signature);
			ast->value.asFunctionCall->id->tag = lmk_str_cloneString(this->value.asFunctionCall->id->tag);
			ast->value.asFunctionCall->id->template = null;
		}	break;

		case AST_FunctionDeclaration: {
			ast->value.asFunction = lmk_alloc_alloc(__arena, sizeof(LmkFunction));
			ast->value.asFunction->children = lmk_vec_init(TypePointer);
			ast->value.asFunction->locals = this->value.asFunction->locals;
			ast->value.asFunction->params = lmk_vec_init(TypePointer);
			ast->value.asFunction->returnType = this->value.asFunction->returnType;
			ast->value.asFunction->typeClass = this->value.asFunction->typeClass;
			ast->value.asFunction->signature = lmk_str_cloneString(this->value.asFunction->signature);
			ast->value.asFunction->tag = lmk_str_cloneString(this->value.asFunction->tag);
			ast->value.asFunction->template = this->value.asFunction->template;
			ast->value.asFunction->type = this->value.asFunction->type;
			ast->value.asFunction->typename = lmk_str_cloneString(this->value.asFunction->typename);
		}	break;

		case AST_BaseDeclaration: {
			ast->value.asBase = lmk_alloc_alloc(__arena, sizeof(LmkBase));
			ast->value.asBase->functions = lmk_vec_init(TypePointer);
			ast->value.asBase->template = this->value.asBase->template;
			ast->value.asBase->tag = lmk_str_cloneString(this->value.asBase->tag);
		}	break;

		case AST_ClassDeclaration: {
			ast->value.asClass = lmk_alloc_alloc(__arena, sizeof(LmkClass));
			ast->value.asClass->children = lmk_vec_init(TypePointer);
			ast->value.asClass->dependencies = lmk_vec_init(TypePointer);
			ast->value.asClass->fields = this->value.asClass->fields;
			ast->value.asClass->base = this->value.asClass->base;
			ast->value.asClass->tag = lmk_str_cloneString(this->value.asClass->tag);
			ast->value.asClass->template = this->value.asClass->template;
			ast->value.asClass->original = this->value.asClass->original;
		}	break;

		case AST_FunctionalType: {
			ast->value.asFunctionalType = lmk_alloc_alloc(__arena, sizeof(LmkFunctionalType));
			ast->value.asFunctionalType->flags = this->value.asFunctionalType->flags;
			ast->value.asFunctionalType->signature = lmk_str_cloneString(this->value.asFunctionalType->signature);
			ast->value.asFunctionalType->params = lmk_vec_init(TypePointer);
			ast->value.asFunctionalType->returnType = this->value.asFunctionalType->returnType;
			ast->value.asFunctionalType->type = this->value.asFunctionalType->type;
			ast->value.asFunctionalType->typename = lmk_str_cloneString(this->value.asFunctionalType->typename);
		}	break;

		case AST_FunctionArgument: {
			ast->value.asArgument = this->value.asArgument;
		}	break;

		case AST_If:
		case AST_While:
		case AST_When: {
			ast->value.asIf = lmk_alloc_alloc(__arena, sizeof(LmkIf));
			ast->value.asIf->children = lmk_vec_init(TypePointer);
			ast->value.asIf->elseBranch = null;
			ast->value.asIf->condition = this->value.asIf->condition;
		}	break;

		case AST_Directive: {
			ast->value.asDirective = lmk_alloc_alloc(__arena, sizeof(LmkStatement));
			ast->value.asDirective->arg1 = this->value.asDirective->arg1;
			ast->value.asDirective->arg2 = this->value.asDirective->arg2;
			ast->value.asDirective->dir = this->value.asDirective->dir;
		}	break;

		case AST_ObjectReference:
		case AST_StaticReference:
		case AST_Expression: {
			ast->value.asExpression = lmk_alloc_alloc(__arena, sizeof(LmkExpression));
			ast->value.asExpression->lhs = this->value.asExpression->lhs;
			ast->value.asExpression->rhs = this->value.asExpression->rhs;
			ast->value.asExpression->op = this->value.asExpression->op;
			ast->value.asExpression->type = this->value.asExpression->type;
			ast->value.asExpression->typeClass = this->value.asExpression->typeClass;
			ast->value.asExpression->typename = this->value.asExpression->typename;
		}	break;

		case AST_Else:
		case AST_Forever:
		case AST_TupleLiteral:
		case AST_TupleType: {
			ast->value.children = lmk_vec_init(TypePointer);
		}	break;

		default: {
			printf("Cause: %d\n", this->type);
			__lmkPrintError(this->source, "Unsupported AST type.", this->line, this->column, true);
		}	break;
	}

	return ast;
}

static inline void lmk_terminateDuplicateUseInScope(LmkTemplate* this, LmkAst* ast) {
	char buffer[512];
	snprintf(buffer, 512, "Duplicate use of the identifier '%s' for a generic type in the same template.", ast->id->raw);
	__lmkPrintError(ast->source, buffer, ast->line, ast->column, true);	
}

inline static LmkTemplate* lmk_template_init() {
	LmkTemplate* template = lmk_alloc_alloc(__arena, sizeof(LmkTemplate));
	template->isDeclaration = true;
	template->list = lmk_vec_init(TypePointer);
	template->unsatisfiedEntries = 0;
	template->value = lmk_str_init(null, true);
	return template;
}

inline static void lmk_template_addChild(LmkTemplate* this, LmkAst* ast) {
	LmkVector* children = this->list;

	// For each child in this namespace.
	for(LmkAst* child = lmk_vec_next(children); is_not_undefined(child); child = lmk_vec_next(children)) {
		if(is_undefined(child->id)) {
			// If this has no identifier, skip it.
			continue;
		}

		if(child->type == AST_GenericType && lmk_str_equals(child->id, ast->id)) {
			lmk_terminateDuplicateUseInScope(this, ast);
		}
	}

	// Else, we just push it.
	lmk_vec_push(children, ast);
}

inline static LmkAst* lmk_groupType_substitute(LmkParser* this, LmkAst* context, LmkAst* type, LmkAst* generic, LmkAst* substitute) {
	LmkVector* group;

	LmkAst* modified = lmk_ast_copy(type);
	LmkVector* values;

	//? If this is a functional type...
	if(type->resolvedType == AST_FunctionalType) {
		values = modified->value.asFunctionalType->params; 
		group = type->value.asFunctionalType->params;
	}

	//? If this is a tuple type.
	else {
		values = modified->value.children;
		group = type->value.children;
	}

	// Something else.
	LmkAst* single = lmk_vec_next(group);

	// While there is still more to consider...
	while(is_not_undefined(single)) {
		// If this is a group type...
		if(single->type == AST_FunctionalType || single->type == AST_TupleType) {
			lmk_vec_push(values, lmk_groupType_substitute(this, context, single, generic, substitute));
		}
		
		// If this is the right generic type...
		else if(single->type == AST_GenericType && lmk_str_equals(generic->id, single->id)) {
			lmk_vec_push(values, substitute);
		}

		// If this is something that might be generic.
		else if(single->type == AST_ClassDeclaration && is_not_undefined(single->value.asClass->template)) {
			lmk_vec_push(values, lmk_genericType_substitute(this, context, single, generic, substitute));
		}

		//* On the off-chance, just put whatever was there back.
		else {
			lmk_vec_push(values, single);
		}

		// Move.
		single = lmk_vec_next(group);
	}

	// After building the substituted group type, fix the alias.
	lmk_str_replace(modified->alias, generic->alias, substitute->alias);

	// If this is a functional type...
	if(modified->resolvedType == AST_FunctionalType) {
		lmk_str_replace(modified->value.asFunctionalType->signature, generic->alias, substitute->alias);
		lmk_str_replace(modified->alias, generic->alias, substitute->alias);

		// If the return type of this function is shaky
		if(lmk_str_equals(modified->value.asFunctionalType->returnType->alias, generic->alias)) {
			modified->value.asFunctionalType->returnType = substitute;	
		}
	}

	// Return what we have modified.
	return modified;
}

inline static LmkAst* lmk_genericType_substitute(LmkParser* this, LmkAst* context, LmkAst* type, LmkAst* generic, LmkAst* substitute) {
	LmkTemplate* template = null;

	if(type->type == AST_ClassDeclaration) {
		template = type->value.asClass->template;
	}

	else if(type->type == AST_BaseDeclaration) {
		template = type->value.asBase->template;
	}

	// If this was an accident...
	if(is_undefined(template)) {
		return type;
	}

	LmkTemplate* values = lmk_template_init();
	lmk_str_pushString(values->value, template->value);

	// This is how we do... 
	size_t old = template->list->cursor;
	template->list->cursor = 0;
	LmkAst* single = lmk_vec_next(template->list);

	// This is fair.
	while(is_not_undefined(single)) {
		// If this is a group type...
		if(single->type == AST_FunctionalType || single->type == AST_TupleType) {
			lmk_vec_push(values->list, lmk_groupType_substitute(this, context, single, generic, substitute));
		}
		
		// If this is the right generic type...
		else if(single->type == AST_GenericType && lmk_str_equals(generic->id, single->id)) {
			lmk_vec_push(values->list, substitute);
		}

		// If this is something that might be generic.
		else if(single->type == AST_ClassDeclaration && is_not_undefined(single->value.asClass->template)) {
			lmk_vec_push(values->list, lmk_genericType_substitute(this, context, single, generic, substitute));
		}

		//* On the off-chance, just put whatever was there back.
		else {
			lmk_vec_push(values->list, single);
		}

		// Move to the next.
		single = lmk_vec_next(template->list);
	}

	// Replace the literal value of the template with our concerned data type.
	template->list->cursor = old;
	lmk_str_replace(values->value, generic->alias, substitute->alias);

	// Keep the proposed identifier stored here 
	LmkString* id = lmk_str_init(null, true);
	lmk_str_pushString(id, type->id);
	lmk_str_pushString(id, values->value);

	// Now this is where everything gets interesting...
	LmkAst* found = lmk_ast_getChild(type->context, id, false);

	// If we have already generated this substitution...
	if(is_undefined(found)) {
		return lmk_parser_substituteTypeTemplate(this, context, type, values);
	}

	else 
		return found;
}

inline static LmkAst* lmk_template_substituteExpression(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute) {
	if(original->type != AST_Expression) {
		return original;
	}

	LmkExpression* expr = original->value.asExpression;

	if(expr->op == ASTOp_Typecast) {
		LmkAst* lhs = expr->lhs;
		LmkAst* type = expr->rhs;

		//? If this type is not a generic type AND/OR not the one we are looking for...
		if(!(type->type == AST_GenericType && lmk_str_equals(type->alias, generic->alias))) {
			return original; //! Return this since it needs no changing.
		}

		// Let us check if this is a generic type...
		LmkAst* ast = lmk_ast_copy(original);
		LmkExpression* newExpr = ast->value.asExpression;
		newExpr->lhs = lmk_template_substitute(this, context, lhs, generic, substitute);
		newExpr->rhs = substitute;

		// This is the new expression.
		return ast;
	}

	else if(expr->op == ASTOp_SizeOf) {
		// Extract the type from this expression..
		LmkAst* type = expr->lhs;

		//? If this type is not a generic type AND/OR not the one we are looking for...
		if(!(type->type == AST_GenericType && lmk_str_equals(type->alias, generic->alias))) {
			return original; //! Return this since it needs no changing.
		}

		LmkAst* ast = lmk_ast_copy(original);
		LmkExpression* newExpr = ast->value.asExpression;
		newExpr->lhs = substitute;
		return ast;
	}

	// Then clone the expression.
	LmkAst* clone = lmk_ast_copy(original);
	expr = clone->value.asExpression;

	//? If the left hand side is not undefined and it is something worth substituting...
	if(is_not_undefined(expr->lhs)) {
		expr->lhs = lmk_template_substitute(this, context, expr->lhs, generic, substitute);
	}

	//? If the left hand side is not undefined and it is something worth substituting...
	if(is_not_undefined(expr->rhs)) {
		expr->rhs = lmk_template_substitute(this, context, expr->rhs, generic, substitute);
	}

	return clone;
}

inline static LmkAst* lmk_template_substituteDirective(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute) {
	LmkAst* cloned = lmk_ast_copy(original);
	LmkStatement* directive = cloned->value.asDirective;

	if(directive->dir == ASTDirective_Return) {
		if(is_not_undefined(directive->arg1)) {
			directive->arg1 = lmk_template_substituteExpression(this, context, directive->arg1, generic, substitute);
		}
		
		if(is_not_undefined(directive->arg2)) {
			directive->arg2 = lmk_template_substituteExpression(this, context, directive->arg2, generic, substitute);
		}
	}
	
	return cloned;
}

inline static LmkAst* lmk_template_substituteReference(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute) {
	LmkAst* clone = lmk_ast_copy(original);
	LmkExpression* ref = clone->value.asExpression;

	// First substitute the left and righ hand sides.
	ref->rhs = lmk_template_substitute(this, context, ref->rhs, generic, substitute);

	if(clone->type == AST_StaticReference) {
		ref->lhs = original->value.asExpression->lhs;
	}

	else {
		ref->lhs = lmk_template_substitute(this, context, ref->lhs, generic, substitute);
	}

	//? Return what we have cloned.
	return clone;
}

inline static LmkAst* lmk_template_substituteFunctionCall(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute) {
	LmkFunctionCall* fnCall = original->value.asFunctionCall;

	// Copy this.
	LmkAst* ast = lmk_ast_copy(original);
	fnCall = ast->value.asFunctionCall;

	//* So... there is work that needs to be done on this one... first, clean the signature of the function call.
	lmk_str_replace(fnCall->id->signature, generic->alias, substitute->alias);

	//* Fetch the original function call.
	LmkFunctionCall* originalCall = original->value.asFunctionCall;

	//? Add all the right parameters
	for(int i = 0; i < originalCall->params->length; i++) {
		LmkAst* param = lmk_vec_itemAt(originalCall->params, i);

		//* Add this parameter.
		lmk_vec_push(fnCall->params, lmk_template_substitute(this, context, param, generic, substitute));
	}

	//? If this has generics worth substituting...
	if(is_not_undefined(originalCall->template) && originalCall->template->unsatisfiedEntries > 0) {	
		//* Next we fetch the template and operate upon it.
		LmkTemplate* template = originalCall->template;
		LmkTemplate* values = lmk_template_init();
		lmk_str_pushString(values->value, template->value);

		// This is how we do... 
		LmkAst* single = lmk_vec_next(template->list);

		// This is fair.
		while(is_not_undefined(single)) {
			// If this is a group type...
			if(single->type == AST_FunctionalType || single->type == AST_TupleType) {
				lmk_vec_push(values->list, lmk_groupType_substitute(this, context, single, generic, substitute));
			}
		
			// If this is the right generic type...
			else if(single->type == AST_GenericType && lmk_str_equals(generic->id, single->id)) {
				lmk_vec_push(values->list, substitute);
			}

			// If this is something that might be generic.
			else if(single->type == AST_ClassDeclaration && is_not_undefined(single->value.asClass->template)) {
				lmk_vec_push(values->list, lmk_genericType_substitute(this, context, single, generic, substitute));
			}

			//* On the off-chance, just put whatever was there back.
			else {
				lmk_vec_push(values->list, single);
			}

			// Move to the next.
			single = lmk_vec_next(template->list);
		}

		// Replace the literal value of the template with our concerned data type.
		lmk_str_replace(values->value, generic->alias, substitute->alias);

		// Replace the function call's generics with this.
		fnCall->template = fnCall->id->template = values;
	}

	//* Return the substituted function call.
	return ast;
}

inline static LmkAst* lmk_template_substituteFunctionArgument(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute) {
	LmkAst* clone = lmk_ast_copy(original);
	clone->value.asArgument = lmk_template_substitute(this, context, original->value.asArgument, generic, substitute);
	return clone;
}

inline static LmkAst* lmk_template_substitute(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute) {
	if(original->type == AST_VariableDeclaration) {
		if(is_undefined(original->value.asValue->typeClass)) {
			LmkAst* ast = lmk_ast_copy(original);
			LmkVariable* var = ast->value.asValue;

			// If the type of this variable is not identified...
			var->initialValue = lmk_template_substitute(this, context, var->initialValue, generic, substitute);
			return ast;
		}

		LmkAst* ast = lmk_ast_copy(original);
		LmkVariable* var = ast->value.asValue;

		//? If the type of this variable is a grouped type... we might need to do things differently.
		if(var->type == ValueType_Functional || var->type == ValueType_Tuple) {
			var->typeClass = lmk_groupType_substitute(this, context, var->typeClass, generic, substitute);
			var->typename = var->typeClass->alias;
		}

		//? If the type of our copy is this generic type...
		else if(var->typeClass == generic || lmk_str_equals(var->typeClass->alias, generic->alias)) {
			var->typeClass = substitute;
			var->typename = substitute->alias;

			if(substitute->type == AST_GenericType) {
				var->type = ValueType_Template;
			}

			else if(substitute->type == AST_TupleType) {
				var->type = ValueType_Tuple;
			}

			else if(substitute->type == AST_FunctionalType) {
				var->type = ValueType_Functional;
			}

			else {
				var->type = ValueType_Concrete;
			}
		}

		//? Next, we check if this is a template type.
		else if(is_not_undefined(var->typeClass->value.asClass->template) && !(var->typeClass == context || lmk_str_equals(var->typeClass->alias, context->alias))) {
			var->typeClass = lmk_genericType_substitute(this, context, var->typeClass, generic, substitute);
			var->typename = var->typeClass->alias;
		}

		//? If this is a concrete value type... do nothing.
		else if(var->type == ValueType_Concrete || var->type == ValueType_Template) {}

		//? If there ain't nothing here.
		else if(is_undefined(var->typeClass)) {}

		//! Log this peculiar case so we handle it later.
		else {
			LmkToken* token = lmk_parser_peek(this, 0); 
			printf("\nCurrently At: '%s'::[%ld, %ld]\nVariable Type: %d of %d for '%s'\nReturn Type: %s\n", this->file->raw, token->line, token->column, var->type, original->type, lmk_str_toCString(original->alias), lmk_str_toCString(var->typename));
		}

		// If this is defined...
		if(is_not_undefined(var->initialValue)) {
			//? This is fair enough.
			var->initialValue = lmk_template_substitute(this, context, var->initialValue, generic, substitute);
		}

		// Return this edited version
		return ast;
	}

	else if(original->type == AST_FunctionDeclaration) {		
		LmkAst* ast = lmk_ast_copy(original);
		LmkFunction* fn = ast->value.asFunction;

		// Perform the string replacements.
		lmk_str_replace(fn->signature, generic->alias, substitute->alias);

		//? If the type of this variable is a grouped type... we might need to do things differently.
		if(fn->type == ValueType_Functional || fn->type == ValueType_Tuple) {
			fn->returnType = lmk_groupType_substitute(this, context, fn->returnType, generic, substitute);
			fn->typename = fn->returnType->alias;
		}

		//? If the type of our copy is this generic type...
		else if(fn->returnType == generic || lmk_str_equals(fn->returnType->alias, generic->alias)) {
			fn->returnType = substitute;
			fn->typename = substitute->alias;
		}

		//? Next, we check if this is a template type.
		else if(is_not_undefined(fn->returnType->value.asClass->template) && !(fn->returnType == context || lmk_str_equals(fn->returnType->alias, context->alias))) {
			fn->returnType = lmk_genericType_substitute(this, context, fn->returnType, generic, substitute);
			fn->typename = fn->returnType->alias;
		}

		//? If this is a void return type, we do nothing.
		else if(str_equals(fn->typename, "std::lmk::base::fn")) {}

		//? If this is a concrete value type... do nothing.
		else if(fn->type == ValueType_Concrete || fn->type == ValueType_Template) {}

		//! Log this peculiar case so we handle it later.
		else {
			LmkToken* token = lmk_parser_peek(this, 0); 
			printf("\nCurrently At: '%s'::[%ld, %ld]\nVariable Type: %d of %d for '%s'\nReturn Type: %s\n", this->file->raw, token->line, token->column, fn->type, original->type, lmk_str_toCString(original->alias), lmk_str_toCString(fn->typename));
		}

		// First, handle the parameters.	
		LmkAst* param = lmk_vec_next(original->value.asFunction->params);

		// While there is still more to work with...
		while(is_not_undefined(param)) {
			// This works pretty well.
			lmk_vec_push(fn->params, lmk_template_substitute(this, context, param, generic, substitute));

			// Move forward.
			param = lmk_vec_next(original->value.asFunction->params);
		}

		// Now... we handle the children.
		LmkAst* child = lmk_vec_next(original->value.asFunction->children);

		// While there is still more to work with...
		while(is_not_undefined(child)) {
			// This works pretty well.
			lmk_vec_push(fn->children, lmk_template_substitute(this, context, child, generic, substitute));

			// Move forward.
			child = lmk_vec_next(original->value.asFunction->children);
		}

		// Return the end result.
		return ast;
	}

	else if(original->type == AST_BaseDeclaration) {
		// First, copy it out.
		LmkAst* ast = lmk_ast_copy(original);

		// Something like this.
		LmkAst* child = lmk_vec_next(original->value.asBase->functions);

		// This is fair enough.
		while(is_not_undefined(child)) {
			// This is fine.
			lmk_vec_push(ast->value.asBase->functions, lmk_template_substitute(this, original, child, generic, substitute));

			// Move forward.
			child = lmk_vec_next(original->value.asBase->functions);
		}

		// Return this updated AST.
		return ast;
	}

	else if(original->type == AST_ClassDeclaration) {
		// First, make a copy of this class.
		LmkAst* ast = lmk_ast_copy(original);

		for(int i = 0; i < original->value.asClass->dependencies->length; i++) {
			// Get the child and fix it.
			LmkAst* child = lmk_vec_itemAt(original->value.asClass->dependencies, i);

			// Fix all generic dependencies we MIGHT have. For instance Iterable<T> and so on.
			// The reason we do this is that there is a requirement that everything lines up properly.
			lmk_vec_push(ast->value.asClass->dependencies, lmk_genericType_substitute(this, context, child, generic, substitute));
		}

		for(int i = 0; i < original->value.asClass->children->length; i++) {
			// Get the child and fix it.
			LmkAst* child = lmk_vec_itemAt(original->value.asClass->children, i);

			// Fix the children then.
			lmk_vec_push(ast->value.asClass->children, lmk_template_substitute(this, original, child, generic, substitute));
		}

		// Return this AST as we have it.
		return ast;
	}

	else if(
		original->type == AST_If || original->type == AST_When || 
		original->type == AST_While
	) {
		// We do this.
		LmkAst* ast = lmk_ast_copy(original);
		ast->value.asIf->condition = lmk_template_substitute(this, context, original->value.asIf->condition, generic, substitute);

		// Fetch the conditional statement.
		LmkIf* ifStmt = original->value.asIf;

		// This is fair enough.
		LmkAst* child = lmk_vec_next(ifStmt->children);

		// This is fair.
		while(is_not_undefined(child)) {
			// Push this to the top.
			lmk_vec_push(ast->value.asIf->children, lmk_template_substitute(this, context, child, generic, substitute));

			// Move forward.
			child = lmk_vec_next(ifStmt->children);
		}

		// If this has an else branch.
		if(is_not_undefined(ifStmt->elseBranch)) {
			ast->value.asIf->elseBranch = lmk_template_substitute(this, context, ifStmt->elseBranch, generic, substitute);
		}

		// Return this modified ast.
		return ast;
	}

	else if(
		original->type == AST_Else || original->resolvedType == AST_When ||
		original->type == AST_Forever || original->resolvedType == AST_While
	) {
		LmkAst* ast = lmk_ast_copy(original);

		// This is fair enough.
		LmkAst* child = lmk_vec_next(original->value.children);

		// This is fair.
		while(is_not_undefined(child)) {
			// Push this to the top.
			lmk_vec_push(ast->value.children, lmk_template_substitute(this, context, child, generic, substitute));

			// Move forward.
			child = lmk_vec_next(original->value.children);
		}

		// Return this modified AST.
		return ast;
	}

	else if(original->type == AST_GenericType && lmk_str_equals(original->alias, generic->alias)) {
		return substitute;
	}

	else if(original->type == AST_FunctionCall) {
		return lmk_template_substituteFunctionCall(this, context, original, generic, substitute);
	}

	else if(original->type == AST_FunctionArgument) {
		return lmk_template_substituteFunctionArgument(this, context, original, generic, substitute);
	}

	else if(original->type == AST_Directive) {
		return lmk_template_substituteDirective(this, context, original, generic, substitute);
	}

	else if(original->type == AST_Expression) {
		return lmk_template_substituteExpression(this, context, original, generic, substitute);
	}

	else if(original->type == AST_StaticReference || original->type == AST_ObjectReference) {
		return lmk_template_substituteReference(this, context, original, generic, substitute);
	}

	else {
		return original;
	}
}

inline static void lmk_template_fixBroken(LmkAst* originalSymbol, LmkAst* child, LmkAst* modified) {
	//? If this is a function...
	if(child->resolvedType == AST_FunctionDeclaration) {
		//? If this is a constructor or has this as its return type...
		if(child->value.asFunction->returnType == originalSymbol) {
			child->value.asFunction->returnType = modified; // Update the return type.
			child->value.asFunction->typename = modified->alias;
		}
	
		// Extract the function
		LmkFunction* fn = child->value.asFunction;

		// This is fair
		for(int i = 0; i < fn->params->length; i++) {
			LmkAst* single = lmk_vec_itemAt(fn->params, i);

			// This works pretty well.
			lmk_template_fixBroken(originalSymbol, single, modified);

			// Move forward.
			single = lmk_vec_next(fn->params);
		}


		for(int i = 0; i < fn->children->length; i++) {
			LmkAst* single = lmk_vec_itemAt(fn->children, i);

			// This works pretty well.
			lmk_template_fixBroken(originalSymbol, single, modified);

			// Move forward.
			single = lmk_vec_next(fn->children);
		}
	}

	//? So we see.
	else if(child->resolvedType == AST_VariableDeclaration && child->value.asValue->typeClass == originalSymbol) {
		child->value.asValue->typeClass = modified;
		child->value.asValue->typename = modified->alias;
	}

	//? This is fair enough.
	else if(child->resolvedType == AST_If || child->resolvedType == AST_When || child->resolvedType == AST_While) {
		// Fetch the conditional statement.
		LmkIf* ifStmt = child->value.asIf;

		// This is fair enough.
		LmkAst* current = lmk_vec_next(ifStmt->children);

		// This is fair.
		while(is_not_undefined(current)) {
			// This is the right parent
			current->parent = child;

			// Push this to the top.
			lmk_template_fixBroken(originalSymbol, current, modified);

			// Move forward.
			current = lmk_vec_next(ifStmt->children);
		}

		// If this has an else branch.
		if(is_not_undefined(ifStmt->elseBranch)) {
			lmk_template_fixBroken(originalSymbol, ifStmt->elseBranch, modified);	
		}
	}

	//? Again, fair enough.
	else if(
		child->resolvedType == AST_Else || child->resolvedType == AST_When ||
		child->resolvedType == AST_Forever || child->resolvedType == AST_While
	) {
		// This is fair enough.
		LmkAst* current = lmk_vec_next(child->value.children);

		// This is fair.
		while(is_not_undefined(current)) {
			// This is the right parent
			current->parent = child;

			// Push this to the top.
			lmk_template_fixBroken(originalSymbol, current, modified);

			// Move forward.
			current = lmk_vec_next(child->value.children);
		}
	}

}

LmkAst* lmk_parser_getGenericType(LmkParser* this, LmkAst* context, LmkString* id) {
	if(
		(context->type != AST_BaseDeclaration && context->type != AST_ClassDeclaration && context->type != AST_FunctionDeclaration) ||
		(context->type == AST_BaseDeclaration && is_undefined(context->value.asBase->template)) ||
		(context->type == AST_ClassDeclaration && is_undefined(context->value.asClass->template)) ||
		(context->type == AST_FunctionDeclaration && is_undefined(context->value.asFunction->template))
	) {
		return null;
	}

	// This is fair enough.
	LmkTemplate* template;

	//* We get the template.
	if(context->type == AST_BaseDeclaration) {
		template = context->value.asBase->template;
	}

	else if(context->type == AST_ClassDeclaration) {
		template = context->value.asClass->template;
	}

	else {
		template = context->value.asFunction->template;
	}

	// Check each child in the template.
	for(LmkAst* child = lmk_vec_next(template->list); is_not_undefined(child); child = lmk_vec_next(template->list)) {
		if(lmk_str_equals(child->id, id)) {
			template->list->cursor = 0;
			return child;
		}
	}

	// This is fair enough.
	return null;
}

LmkTemplate* lmk_parser_parseTemplateDeclaration(LmkParser* this,  LmkAst* context) {
	// First, eat the '<' that opens up the token.
	lmk_parser_eat(this, TokenLesser, "the '<' token to start the argument list for this template declaration");

	// Next, it is time to start building the template.	
	LmkTemplate* template = lmk_template_init();
	lmk_str_push_char(template->value, '<'); // Append the angular start of this to this place template's value.

	// This is fine.
	LmkToken* token = lmk_parser_peek(this, 0);

	// While this is not the end of this.
	while(token->type != TokenGreater) {
		// First, eat the type token.
		lmk_parser_eat(this, TokenTypename, "the `type` keyword to start the declaration of this current template parameter");

		// Next, eat the identifier.
		token = lmk_parser_eat(this, TokenIdentifier, "an identifier for this generic type in the template");

		// This is fair enough.
		LmkAst* typeId = lmk_ast_init(AST_GenericType, context, context->type == AST_Namespace ? context : context->context, token->line, token->column);
		typeId->id = token->value;
		typeId->alias = lmk_str_init("$$", true);

		// Increase the number of unsatisfied entries by 1.
		template->unsatisfiedEntries++;

		// Add the identifier to the end of this typeId.
		lmk_str_pushString(typeId->alias, token->value);
		lmk_str_pushString(template->value, typeId->alias);

		// Look ahead one time.
		token = lmk_parser_peek(this, 0);

		// Next, we move forward.
		if(token->type == TokenLogicalNot || token->type == TokenLogicalEquals) {
			// Initialize the filters for this template type.
			typeId->value.asGenericType->filters = lmk_vec_init(TypePointer);
			typeId->value.asGenericType->disallow = token->type == TokenLogicalNot; // Is this a filter that does not allow for anything?

			// This is fair enough.
			lmk_parser_eat(this, token->type, __FILE__);
			lmk_parser_eat(this, TokenLParen, "left parenthesis '(' to indicate the beginning of the list of valid types for a template type substitution");

			// Advance this one more time.
			token = lmk_parser_peek(this, 0);

			// While we are not yet at the end of this list...
			while(token->type != TokenRParen) {
				// This seems fun to do.
				LmkAst* result = lmk_parser_parseTypeIdentifier(this, context, context); // Find the base class that has that name

				// Now, we look for the base that has this identifier.
				if(is_not_undefined(result)) {
					lmk_vec_push(typeId->value.asGenericType->filters, result);
				}

				// Look away at the end of this.
				token = lmk_parser_peek(this, 0);

				// If this should be a comma
				if(token->type != TokenRParen) {
					// Then it should be a comma
					lmk_parser_eat(this, TokenComma, "a comma ',' to separate the list of arguments for a generic filter.");

					// Look forward then.
					token = lmk_parser_peek(this, 0);
				}
			}

			// We do this.
			lmk_parser_eat(this, TokenRParen, "failed to eat the right parenthesis " __FILE__);

			// Look ahead.
			token = lmk_parser_peek(this, 0);
		}

		// Push this template to the template list.
		lmk_template_addChild(template, typeId);

		// Next, we move forward.
		if(token->type != TokenGreater) {
			// Then it should be a comma
			lmk_parser_eat(this, TokenComma, "a comma ',' to separate the list of arguments for a generic template");

			// Push a comma
			lmk_str_push(template->value, ", "); // Append the angular start of this to this place template's value.

			// Look forward then.
			token = lmk_parser_peek(this, 0);
		}
	}

	// Move forward
	lmk_parser_eat(this, TokenGreater, "the '>' token to close this list of template parameters");
	lmk_str_push_char(template->value, '>'); // Append the angular start of this to this place template's value.

	// Return the template.
	return template;
}

LmkTemplate* lmk_parser_parseTemplateUtilization(LmkParser* this,  LmkAst* context, LmkAst* parent) {
	// First, eat the '<' that opens up the token.
	lmk_parser_eat(this, TokenLesser, "the '<' token to start the argument list for this template utilization");

	// Next, it is time to start building the template.	
	LmkTemplate* template = lmk_template_init();
	template->isDeclaration = false;
	lmk_str_push_char(template->value, '<'); // Append the angular start of this to this place template's value.

	// This is fine.
	LmkToken* token = lmk_parser_peek(this, 0);

	// While this is not the end of this.
	while(token->type != TokenGreater) {
		// First, eat the type token.
		if(token->type == TokenTypename) {
			lmk_parser_eat(this, TokenTypename, "the `type` keyword to start the declaration of this current generic type");

			// Next, eat the identifier.
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier for this generic type in the template");

			// This is fair enough.
			LmkAst* typeId = lmk_ast_init(AST_GenericType, parent, context, token->line, token->column);
			typeId->id = token->value;
			typeId->alias = lmk_str_init("$$", true);

			// Increase the number of unsatisfied entries by 1.
			template->unsatisfiedEntries++;

			// Add the identifier to the end of this typeId.
			lmk_str_pushString(typeId->alias, token->value);
			lmk_str_pushString(template->value, typeId->alias);

			// Push this template to the template list.
			lmk_template_addChild(template, typeId);
		}

		else {
			// Next, parse the type identifier
			LmkAst* typeId = lmk_parser_parseTypeIdentifier(this, context, parent);

			// If this is undefined...
			if(is_undefined(typeId)) {
				char buffer[512];
				snprintf(buffer, 512, "The name '%s' does not denote the name of any type.", token->value->raw);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
				return null;
			}

			// If this is a class declaration...
			if(typeId->resolvedType == AST_GenericType || (typeId->type == AST_ClassDeclaration && is_not_undefined(typeId->value.asClass->template) && typeId->value.asClass->template->unsatisfiedEntries > 0)) {
				template->unsatisfiedEntries++;
			}

			// Add the identifier to the end of this typeId.
			lmk_str_pushString(template->value, typeId->alias);

			// Push this template to the template list.
			lmk_template_addChild(template, typeId);
		}

		// Look ahead one time.
		token = lmk_parser_peek(this, 0);

		// Next, we move forward.
		if(token->type != TokenGreater) {
			// Then it should be a comma
			lmk_parser_eat(this, TokenComma, "a comma ',' to separate the list of arguments for a generic substitution");

			// Push a comma
			lmk_str_push(template->value, ", "); // Append the angular start of this to this place template's value.

			// Look forward then.
			token = lmk_parser_peek(this, 0);
		}
	}

	// Move forward
	lmk_parser_eat(this, TokenGreater, "the '>' token to close this list of template arguments");
	lmk_str_push_char(template->value, '>'); // Append the angular start of this to this place template's value.

	// Return the template.
	return template;
}

LmkAst* lmk_parser_substituteTypeTemplate(LmkParser* this, LmkAst* context, LmkAst* originalSymbol, LmkTemplate* template) {
	// The token we would consider using when reporting errors.
	LmkToken* token = lmk_parser_peek(this, 0);

	// The original template we use here.
	LmkTemplate* original;

	//* Set the original template, depending on whatever kind of generic AST this is.
	if(originalSymbol->resolvedType == AST_FunctionDeclaration) {
		original = originalSymbol->value.asFunction->template;
	}

	else if(originalSymbol->resolvedType == AST_ClassDeclaration) {
		original = originalSymbol->value.asClass->template;
	}

	else {
		original = originalSymbol->value.asBase->template;
	}

	//? If there is no need to perform a substitution...
	if(
		is_undefined(original) || 
		original->unsatisfiedEntries == 0 || 
		lmk_str_equals(original->value, template->value)
	) {
		return originalSymbol;
	}

	// What we return at the end of this operation.
	LmkAst* modified = originalSymbol;

	// This is fair enough.
	int i = 0;
	LmkAst* substitute = lmk_vec_itemAt(template->list, i);
	LmkAst* generic = lmk_vec_itemAt(original->list, i);

	while(is_not_undefined(substitute) && is_not_undefined(generic)) {
		//* We only have business with generic types.
		if(generic->type == AST_GenericType) {
			//? If this particular substitution is a generic type AND we have filters for it...	
			if(is_not_undefined(generic->value.asGenericType->filters)) {
				// The next item we compare our substitution against
				LmkAst* match = lmk_vec_next(generic->value.asGenericType->filters);

				// Is this filter additive or subtractive?
				boolean isSubtractive = generic->value.asGenericType->disallow;

				//? Only while there are still more filters to compare it against...
				while(is_not_undefined(match)) {
					// Does it match?
					boolean isMatch = false;
					
					//? If this filter is a base declaration...
					if(match->resolvedType == AST_BaseDeclaration) {
						// Does this class implement the type in question?
						isMatch = lmk_parser_classImplements(substitute, match->alias);
					}

					else {
						isMatch = lmk_str_equals(match->alias, substitute->alias);
					}

					//! If we are NOT supposed to allow this to happen.
					if(isMatch && isSubtractive) {
						char buffer[512];
						snprintf(buffer, 512, "The filtered generic type '%s' for the generic type/function '%s' does not permit substitutions of the type '%s'. This is one of the types that were filtered out. Consider using a type that provides similar functionality and is supported by this filtered generic type.", match->id->raw, originalSymbol->alias->raw, substitute->alias->raw);
						__lmkPrintError(this->file, buffer, token->line, token->column, true);
					}

					//! If this is not a match and this is a generic sum type...
					if(!isMatch && !isSubtractive) {
						char buffer[512];
						snprintf(buffer, 512, "The generic sum type '%s' for the generic type/function '%s' does not permit substitutions of the type '%s'. This is not one of the required types. Consider using a type that provides similar functionality and is supported by this generic sum type.", match->id->raw, originalSymbol->alias->raw, substitute->alias->raw);
						__lmkPrintError(this->file, buffer, token->line, token->column, true);
					}

					// Move forward!!
					match = lmk_vec_next(generic->value.asGenericType->filters);
				}
			}

			// After doing that, we move forward.
			modified = lmk_template_substitute(this, context, modified, generic, substitute);
		}

		// Move forward.
		i += 1;
		substitute = lmk_vec_itemAt(template->list, i);
		generic = lmk_vec_itemAt(original->list, i);
	}

	// Update the identifier and alias of this template.
	lmk_str_pushString(modified->id, template->value);
	lmk_str_pushString(modified->alias, template->value);

	//? If the end result is still what we gave it in the first place...
	if(modified == originalSymbol) {
		return originalSymbol; // Just return early
	}

	//* Update the template of the modified end result to reflect the new changes we have made.
	if(modified->resolvedType == AST_FunctionDeclaration) {
		modified->value.asFunction->template = template;
		modified->value.asFunction->tag = modified->id;
	}

	else if(modified->resolvedType == AST_ClassDeclaration) {
		modified->value.asClass->template = template;

		// Now... we need to fix up any references to this type.
		LmkAst* child = lmk_vec_next(modified->value.asClass->children);

		// While there is still more to eat.
		while(is_not_undefined(child)) {
			// Fix this one when applicable.
			lmk_template_fixBroken(originalSymbol, child, modified);

			// Move forward.
			child->parent = modified;

			// Move forward.
			child = lmk_vec_next(modified->value.asClass->children);
		}

		// If this has more unsatisfied entries than are practical...
		if(template->unsatisfiedEntries == 0) {
			lmk_table_insert(__compiler->typeData, modified->alias, TypeInt, (LmkMapValue) {.as_int = __compiler->types++});
		}
	}

	else {
		modified->value.asBase->template = template;

		// Now... we need to fix up any references to this type.
		LmkAst* child = lmk_vec_next(modified->value.asBase->functions);

		// While there is still more to eat.
		while(is_not_undefined(child)) {
			// Fix this one when applicable.
			lmk_template_fixBroken(originalSymbol, child, modified);

			// Move forward.
			child = lmk_vec_next(modified->value.asBase->functions);
		}
	}

	// Put this in the symbol table so everything synchronizes small.
	lmk_ast_addChild(modified->parent, modified); // Add this to the namespace it needs to be.

	// Return this after we are done tweaking it.
	return modified;
}

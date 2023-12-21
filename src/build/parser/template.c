#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>
#include <lmc/optimize.h>

static void lmk_template_substitute(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute);

static LmkAst* lmk_genericType_substitute(LmkParser* this, LmkAst* context, LmkAst* type, LmkAst* generic, LmkAst* substitute);

static LmkAst* lmk_groupType_substitute(LmkParser* this, LmkAst* context, LmkAst* type, LmkAst* generic, LmkAst* substitute);

inline static boolean lmk_contains_thisOne(LmkBase* base, LmkAst* generic) {
	for(int i = 0; i < base->template->list->length; i++) {
		LmkAst* value = lmk_vec_itemAt(base->template->list, i);

		if(lmk_str_equals(value->alias, generic->alias)) {
			return true;
		}
	}
	
	return false;
}

inline static LmkTemplate* lmk_template_init() {
	LmkTemplate* template = lmk_alloc_alloc(__arena, sizeof(LmkTemplate));
	template->isDeclaration = true;
	template->list = lmk_vec_init(TypePointer);
	template->unsatisfiedEntries = 0;
	template->value = lmk_str_init(null, true);
	return template;
}

static void lmk_vec_setItemAt(Vec(LmkAst*)* this, int index, void* value) {
	if(index >= this->length) {
		return;
	}

	this->raw[index] = value;
}

inline static LmkTemplate* lmk_template_replace(LmkTemplate* this, LmkAst* generic, LmkAst* substitute) {
	LmkTemplate* new = lmk_template_init();
	new->isDeclaration = false;
	lmk_str_pushString(new->value, this->value);

	for(int i = 0; i < this->list->length; i++) {
		LmkAst* value = lmk_vec_itemAt(this->list, i);

		if(value->type == AST_GenericType) {
			if(!lmk_str_equals(value->alias, generic->alias)) {
				lmk_vec_push(new->list, value);
				new->unsatisfiedEntries += 1;
				continue;
			}

			// Add this to the list.
			lmk_vec_push(new->list, substitute);
		}

		else {
			lmk_vec_push(new->list, value);
		}
	}

	// Handle this generic substitution.
	lmk_str_replace(new->value, generic->alias, substitute->alias);

	// Return the new template.
	return new;
}

inline static LmkAst* lmk_groupType_substitute(LmkParser* this, LmkAst* context, LmkAst* type, LmkAst* generic, LmkAst* substitute) {
	LmkVector* group;
	LmkAst* modified = lmk_ast_clone(type);

	//? If this is a functional type...
	if(type->resolvedType == AST_FunctionalType) {
		group = modified->value.asFunctionalType->params;
	}

	//? If this is a tuple type.
	else {
		group = modified->value.children;
	}

	// While there is still more to consider...
	for(int i = 0; i < group->length; i++) {
		LmkAst* single = lmk_vec_itemAt(group, i);

		// If this is a group type...
		if(single->type == AST_FunctionalType || single->type == AST_TupleType) {
			lmk_vec_setItemAt(group, i, lmk_groupType_substitute(this, context, single, generic, substitute));
		}
		
		// If this is the right generic type...
		else if(single->type == AST_GenericType && lmk_str_equals(generic->id, single->id)) {
			lmk_vec_setItemAt(group, i, substitute);
		}

		// If this is something that might be generic.
		else if(single->type == AST_ClassDeclaration && is_not_undefined(single->value.asClass->template)) {
			lmk_vec_setItemAt(group, i, lmk_genericType_substitute(this, context, single, generic, substitute));
		}

		//* On the off-chance, just put whatever was there back.
		else {}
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

	else {
		return found;
	}
}

static inline void lmk_terminateDuplicateUseInScope(LmkTemplate* this, LmkAst* ast) {
	char buffer[512];
	snprintf(buffer, 512, "Duplicate use of the identifier '%s' for a generic type in the same template.", ast->id->raw);
	__lmkPrintError(ast->source, buffer, ast->line, ast->column, true);	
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

inline static void lmk_template_substituteExpression(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute) {
	if(original->type != AST_Expression) {
		return;
	}

	// Extract the expression.
	LmkExpression* expr = original->value.asExpression;

	//? If this is a type cast....
	if(expr->op == ASTOp_Typecast) {
		LmkAst* type = expr->rhs;

		//? If this type is a generic type and it is the one we are looking for...
		if(type->type == AST_GenericType && lmk_str_equals(type->alias, generic->alias)) {
			// Let us check if this is a generic type...
			lmk_template_substitute(this, context, expr->lhs, generic, substitute);
			expr->rhs = substitute;

			// Since this is a compatible typecast...
			expr->typeClass = substitute;
			expr->typename = substitute->alias;

			// Exit this one.
			if(substitute->resolvedType == AST_TupleType) {
				expr->type = ValueType_Tuple;
			}

			else if(substitute->resolvedType == AST_FunctionalType) {
				expr->type = ValueType_Functional;
			}

			else {
				expr->type = ValueType_Concrete;
			}
		}

		//? If this is a group type...
		else if(
			expr->rhs->type == AST_ClassDeclaration &&
			is_not_undefined(expr->rhs->value.asClass->template) && 
			!(expr->rhs == context || lmk_str_equals(expr->rhs->alias, context->alias))
		) {
			// Let us check if this is a generic type...
			lmk_template_substitute(this, context, expr->lhs, generic, substitute);
			expr->rhs = lmk_genericType_substitute(this, context, expr->rhs, generic, substitute);

			// Since this is a compatible typecast...
			expr->typeClass = expr->rhs;
			expr->typename = expr->rhs->alias;
			expr->type = ValueType_Concrete;
		}

		return;
	}

	//? If this is a size-of operation.
	else if(expr->op == ASTOp_SizeOf || expr->op == ASTOp_TypeOf || expr->op == ASTOp_Typename) {
		// Extract the type from this expression..
		LmkAst* type = expr->lhs;

		//? If this type is not a generic type AND/OR not the one we are looking for...
		if(!(type->type == AST_GenericType && lmk_str_equals(type->alias, generic->alias))) {
			return; //! Return this since it needs no changing.
		}

		expr->lhs = substitute;
		return;
	}

	//? If the left hand side is not undefined and it is something worth substituting...
	if(is_not_undefined(expr->lhs)) {
		lmk_template_substitute(this, context, expr->lhs, generic, substitute);
	}

	//? If the left hand side is not undefined and it is something worth substituting...
	if(is_not_undefined(expr->rhs)) {
		lmk_template_substitute(this, context, expr->rhs, generic, substitute);
	}
}

inline static void lmk_template_substituteDirective(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute) {
	LmkStatement* directive = original->value.asDirective;

	if(directive->dir == ASTDirective_Return) {
		if(is_not_undefined(directive->arg1)) {
			lmk_template_substitute(this, context, directive->arg1, generic, substitute);
		}

		if(is_not_undefined(directive->arg2)) {
			lmk_template_substitute(this, context, directive->arg2, generic, substitute);
		}
	}
}

inline static void lmk_template_substituteReference(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute) {
	LmkExpression* ref = original->value.asExpression;

	// First substitute the left and right hand sides.
	lmk_template_substitute(this, context, ref->rhs, generic, substitute);

	if(original->type == AST_ObjectReference) {
		lmk_template_substitute(this, context, ref->lhs, generic, substitute);
	}
}

inline static void lmk_template_substituteFunctionCall(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute) {
	//* Fetch the original function call.
	LmkFunctionCall* fnCall = original->value.asFunctionCall;

	//? Add all the right parameters
	for(int i = 0; i < fnCall->params->length; i++) {
		LmkAst* param = lmk_vec_itemAt(fnCall->params, i);

		//* Fix this argument.
		lmk_template_substitute(this, context, param, generic, substitute);
	}

	if(fnCall->params != fnCall->id->params) {
		for(int i = 0; i < fnCall->id->params->length; i++) {
			LmkAst* param = lmk_vec_itemAt(fnCall->id->params, i);

			//* Fix this argument.
			lmk_template_substitute(this, context, param, generic, substitute);
		}
	}

	//* So... there is work that needs to be done on this one... first, clean the signature of the function call.
	lmk_str_replace(fnCall->id->signature, generic->alias, substitute->alias);

	//? If this has generics worth substituting...
	if(is_not_undefined(fnCall->template) && fnCall->template->unsatisfiedEntries > 0) {	
		//* Next we fetch the template and operate upon it.
		LmkTemplate* template = fnCall->template;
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
}

inline static void lmk_template_substituteFunctionArgument(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute) {
	lmk_template_substitute(this, context, original->value.asArgument, generic, substitute);
}

inline static void lmk_template_substitute(LmkParser* this, LmkAst* context, LmkAst* original, LmkAst* generic, LmkAst* substitute) {
	if(original->type == AST_VariableDeclaration) {
		if(is_undefined(original->value.asValue->typeClass)) {
			LmkVariable* var = original->value.asValue;

			// If the type of this variable is not identified...
			lmk_template_substitute(this, context, var->initialValue, generic, substitute);

			// Just leave.
			return;
		}

		LmkVariable* var = original->value.asValue;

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
			lmk_template_substitute(this, context, var->initialValue, generic, substitute);
		}
	}

	else if(original->type == AST_FunctionDeclaration) {
		// Extract the function.
		LmkFunction* fn = original->value.asFunction;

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
			lmk_template_substitute(this, context, param, generic, substitute);

			// Move forward.
			param = lmk_vec_next(original->value.asFunction->params);
		}

		// Now... we handle the children.
		LmkAst* child = lmk_vec_next(original->value.asFunction->children);

		// While there is still more to work with...
		while(is_not_undefined(child)) {
			// This works pretty well.
			lmk_template_substitute(this, context, child, generic, substitute);

			// Move forward.
			child = lmk_vec_next(original->value.asFunction->children);
		}
	}

	else if(original->type == AST_BaseDeclaration) {
		// Something like this.
		LmkAst* child = lmk_vec_next(original->value.asBase->functions);

		// This is fair enough.
		while(is_not_undefined(child)) {
			// This is fine.
			lmk_template_substitute(this, original, child, generic, substitute);

			// Move forward.
			child = lmk_vec_next(original->value.asBase->functions);
		}
	}

	else if(original->type == AST_ClassDeclaration) {
		//? If this class has dependencies. 
		if(is_not_undefined(original->value.asClass->dependencies))
		for(int i = 0; i < original->value.asClass->dependencies->length; i++) {
			// Get the child and fix it.
			LmkAst* child = lmk_vec_itemAt(original->value.asClass->dependencies, i);

			// Fix all generic dependencies we MIGHT have. For instance Iterable<T> and so on.
			// The reason we do this is that there is a requirement that everything lines up properly.
			lmk_genericType_substitute(this, context, child, generic, substitute);
		}

		for(int i = 0; i < original->value.asClass->children->length; i++) {
			// Get the child and fix it.
			LmkAst* child = lmk_vec_itemAt(original->value.asClass->children, i);

			// Fix the children then.
			lmk_template_substitute(this, original, child, generic, substitute);
		}
	}

	else if(
		original->type == AST_If || original->type == AST_When || 
		original->type == AST_While
	) {
		// We do this.
		lmk_template_substitute(this, context, original->value.asIf->condition, generic, substitute);

		// Fetch the conditional statement.
		LmkIf* ifStmt = original->value.asIf;

		// This is fair enough.
		LmkAst* child = lmk_vec_next(ifStmt->children);

		// This is fair.
		while(is_not_undefined(child)) {
			// Push this to the top.
			lmk_template_substitute(this, context, child, generic, substitute);

			// Move forward.
			child = lmk_vec_next(ifStmt->children);
		}

		// If this has an else branch.
		if(is_not_undefined(ifStmt->elseBranch)) {
			lmk_template_substitute(this, context, ifStmt->elseBranch, generic, substitute);
		}
	}

	else if(
		original->type == AST_Else || original->resolvedType == AST_When ||
		original->type == AST_Forever || original->resolvedType == AST_While
	) {
		// This is fair enough.
		LmkAst* child = lmk_vec_next(original->value.children);

		// This is fair.
		while(is_not_undefined(child)) {
			// Push this to the top.
			lmk_template_substitute(this, context, child, generic, substitute);

			// Move forward.
			child = lmk_vec_next(original->value.children);
		}
	}
	
	else if(original->type == AST_FunctionCall) {
		lmk_template_substituteFunctionCall(this, context, original, generic, substitute);
	}

	else if(original->type == AST_FunctionArgument) {
		lmk_template_substituteFunctionArgument(this, context, original, generic, substitute);
	}

	else if(original->type == AST_Directive) {
		lmk_template_substituteDirective(this, context, original, generic, substitute);
	}

	else if(original->type == AST_Expression) {
		lmk_template_substituteExpression(this, context, original, generic, substitute);
	}

	else if(original->type == AST_StaticReference || original->type == AST_ObjectReference) {
		lmk_template_substituteReference(this, context, original, generic, substitute);
	}

	else if(original->type == AST_Identifier) {
		LmkIdentifier* identifier = original->value.asIdentifier;

		// It is time to refocus this identifier.
		identifier->tagged = lmk_parser_getSymbol(__compiler->parser, original, original->alias);
	}

	else {}
}

inline static LmkTemplate* lmk_getTemplate(LmkAst* originalSymbol) {
	if(originalSymbol->resolvedType == AST_FunctionDeclaration) {
		return originalSymbol->value.asFunction->template;
	}

	else if(originalSymbol->resolvedType == AST_ClassDeclaration) {
		return originalSymbol->value.asClass->template;
	}

	else {
		return originalSymbol->value.asBase->template;
	}
}

inline static void lmk_template_fixBroken(LmkAst* originalSymbol, LmkAst* child, LmkAst* modified) {
	if(is_undefined(child)) {
		return;
	}

	//? If this is a function...
	if(child->type == AST_FunctionDeclaration) {	
		// Extract the function
		LmkFunction* fn = child->value.asFunction;
		
		//? If this is a constructor or has this as its return type...
		if(fn->returnType == originalSymbol) {
			fn->returnType = modified; // Update the return type.
			fn->typename = modified->alias;
		}

		// This is fair
		for(int i = 0; i < fn->params->length; i++) {
			LmkAst* single = lmk_vec_itemAt(fn->params, i);

			// This works pretty well.
			lmk_template_fixBroken(originalSymbol, single, modified);
		}

		for(int i = 0; i < fn->children->length; i++) {
			LmkAst* single = lmk_vec_itemAt(fn->children, i);

			// This works pretty well.
			lmk_template_fixBroken(originalSymbol, single, modified);
		}
	}

	//? So we see.
	else if(child->type == AST_VariableDeclaration) {
		if(child->value.asValue->typeClass == originalSymbol) {
			child->value.asValue->typeClass = modified;
			child->value.asValue->typename = modified->alias;
		}

		// This is fair enough.
		if(is_not_undefined(child->value.asValue->initialValue)) {
			lmk_template_fixBroken(originalSymbol, child->value.asValue->initialValue, modified);
		}
	}

	//? This is fair enough.
	else if(child->type == AST_If || child->type == AST_When || child->type == AST_While) {
		// Fetch the conditional statement.
		LmkIf* ifStmt = child->value.asIf;

		// This is fair
		for(int i = 0; i < ifStmt->children->length; i++) {
			LmkAst* single = lmk_vec_itemAt(ifStmt->children, i);

			// This works pretty well.
			lmk_template_fixBroken(originalSymbol, single, modified);
		}

		// If this has an else branch.
		if(is_not_undefined(ifStmt->elseBranch)) {
			lmk_template_fixBroken(originalSymbol, ifStmt->elseBranch, modified);	
		}
	}

	//? Again, fair enough.
	else if(child->type == AST_Else || child->type == AST_Forever) {
		// This is fair
		for(int i = 0; i < child->value.children->length; i++) {
			LmkAst* single = lmk_vec_itemAt(child->value.children, i);

			// This works pretty well.
			lmk_template_fixBroken(originalSymbol, single, modified);
		}
	}

	//? If this is an expression.
	else if(child->type == AST_Expression || child->type == AST_ObjectReference) {
		LmkExpression* expr = child->value.asExpression; 
		LmkOp op = expr->op;

		//? If this is a typecast and the right hand side is something we do not wish to see...
		if(is_not_undefined(expr->rhs) && op == ASTOp_Typecast && (expr->rhs == originalSymbol || lmk_str_equals(expr->rhs->alias, originalSymbol->alias))) {
			expr->rhs = modified;
			expr->typeClass = modified;
			expr->typename = modified->alias;
		}

		//? If this is one of the 3 reflection helpers. 
		else if(is_not_undefined(expr->lhs) && (expr->lhs == originalSymbol || lmk_str_equals(expr->lhs->alias, originalSymbol->alias)) && (op == ASTOp_SizeOf || op == ASTOp_TypeOf || op == ASTOp_Typename)) {
			expr->lhs = modified;
		}

		else {
			lmk_template_fixBroken(originalSymbol, child->value.asExpression->lhs, modified);
			lmk_template_fixBroken(originalSymbol, child->value.asExpression->rhs, modified);
		}
	}

	//? If this is a directive...
	else if(child->type == AST_Directive) {
		if(child->value.asDirective->dir != ASTDirective_Break && child->value.asDirective->dir != ASTDirective_Continue) {
			lmk_template_fixBroken(originalSymbol, child->value.asDirective->arg1, modified);
			lmk_template_fixBroken(originalSymbol, child->value.asDirective->arg2, modified);
		}
	}

	//? If this is a function call...
	else if(child->type == AST_FunctionCall) {
		LmkFunctionCall* fnCall = child->value.asFunctionCall;

		//? If this is a constructor call...
		if(fnCall->id->constructor) {
			fnCall->template = fnCall->id->template = lmk_getTemplate(modified);
			fnCall->id->tag = lmk_str_cloneString(modified->id);
		}

		//? Add all the right parameters
		for(int i = 0; i < fnCall->params->length; i++) {
			LmkAst* param = lmk_vec_itemAt(fnCall->params, i);

			//* Add this parameter.
			lmk_template_fixBroken(originalSymbol, param, modified);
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
		lmk_parser_eat(this, TokenTypeId, "the `type` keyword to start the declaration of this current template parameter");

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
		if(token->type == TokenTypeId) {
			lmk_parser_eat(this, TokenTypeId, "the `type` keyword to start the declaration of this current generic type");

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
	if(originalSymbol->parent->type != AST_Namespace) {
		__lmkPrintError(originalSymbol->source, "Cannot substitute for a template that does note reside in a namespace", originalSymbol->line, originalSymbol->column, true);
	}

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
	LmkAst* modified = lmk_ast_clone(originalSymbol);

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

			if(modified->type == AST_ClassDeclaration) {
				// First, fix the dependencies
				LmkClass* clazz = modified->value.asClass;

				//? If this has dependencies
				if(is_not_undefined(clazz->dependencies)) {
					// While we are going on...
					for(int i = 0; i < clazz->dependencies->length; i++) {
						// Check this out.
						LmkAst* base = lmk_vec_itemAt(clazz->dependencies, i);

						// We go one.
						if(is_not_undefined(base->value.asBase->template) && lmk_contains_thisOne(base->value.asBase, generic)) {
							// Fetch the new template.
							LmkTemplate* new = lmk_template_replace(base->value.asBase->template, generic, substitute);

							// First, clone this base.
							clazz->dependencies->raw[i] = lmk_parser_substituteTypeTemplate(this, context, base, new);
						}
					}
				}
			}

			// After doing that, we move forward.
			lmk_template_substitute(this, context, modified, generic, substitute);
		}

		// Move forward.
		i += 1;
		substitute = lmk_vec_itemAt(template->list, i);
		generic = lmk_vec_itemAt(original->list, i);
	}

	// Update the identifier and alias of this template.
	lmk_str_pushString(modified->id, template->value);
	lmk_str_pushString(modified->alias, template->value);

	//* Update the template of the modified end result to reflect the new changes we have made.
	if(modified->resolvedType == AST_FunctionDeclaration) {
		modified->value.asFunction->template = template;
		modified->value.asFunction->tag = modified->id;

		//* Fix all the broken stuff in this template function too.
		lmk_template_fixBroken(originalSymbol, modified, modified);

		//? If the context for this has been defined.
		if(is_not_undefined(originalSymbol->context->asContext)) {
			// This 
			lmk_vec_push(((LmkAstContext*)originalSymbol->context->asContext)->functions, lmk_opt_optimizeFunction((LmkASTOptimizer*)this->astOptimizer, this, modified));
		}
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
			child = lmk_vec_next(modified->value.asClass->children);
		}

		//? If the context for this has been defined.
		if(is_not_undefined(originalSymbol->context->asContext)) {
			// This 
			lmk_vec_push(((LmkAstContext*)originalSymbol->context->asContext)->types, lmk_opt_optimizeClass((LmkASTOptimizer*)this->astOptimizer, this, modified));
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

		//? If the context for this has been defined.
		if(is_not_undefined(originalSymbol->context->asContext)) {
			// This 
			lmk_vec_push(((LmkAstContext*)originalSymbol->context->asContext)->types, lmk_opt_optimizeBase((LmkASTOptimizer*)this->astOptimizer, this, modified));
		}
	}

	// Add this to the context it originated from.
	lmk_ast_addChild(originalSymbol->context, modified); // Add this to the namespace it needs to be.

	// Return this after we are done tweaking it.
	return modified;
}

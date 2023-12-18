#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/optimize.h>
#include <lmk/alloc_tracker.h>

static inline void lmk_opt_optimizeReturn(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// Extract the directive first.
	LmkStatement* directive = ast->value.asDirective;

	// This value sha...
	LmkAst* value = directive->arg1;

	// Let us retrieve the function it comes from.
	LmkAst* fn = lmk_ast_getParentFunction(ast);

	//? If this is not yet defined.
	if(is_undefined(fn)) {
		// We start looking for the parent.
		fn = ast->parent;

		while(is_not_undefined(fn) && fn->type != AST_Identifier)
			fn = fn->parent;

		//? If we found the parent function as a value function...
		if(is_not_undefined(fn) && fn->value.asIdentifier->type == ValueType_Functional) {
			fn = fn->value.asIdentifier->tagged;
		}

		//? If we did not...
		else {
			fn = null; // Then we found nothing at all.
		}
	}

	//? If this is not defined...
	if(is_undefined(fn)) {
		__lmkPrintError(ast->source, "Cannot have a return statement outside of a function.", ast->line, ast->column, true);
	}

	// This is fair.
	LmkString* typename = (fn->scope & ASTScope_Local) == ASTScope_Local ? fn->value.asFunction->typeClass->alias : fn->value.asFunction->returnType->alias;

	//? If this is an empty return statement and the function has a return type.
	if(is_undefined(value) && !str_equals(typename, "std::lmk::base::fn")) {
		char buffer[512];
		snprintf(buffer, 512, "This function is must return a value because the return type '%s' expects a value", lmk_str_toCString(typename));
		__lmkPrintError(ast->source, buffer, ast->line, ast->column, true);
	}

	//? If this is not an empty return statement when it should be.
	if(is_not_undefined(value)) {
		//? If this warrants no return value...
		if(str_equals(typename, "std::lmk::base::fn")) {
			char buffer[512];
			snprintf(buffer, 512, "This function returns a value when the return type '%s' does not expect a value", lmk_str_toCString(typename));
			__lmkPrintError(ast->source, buffer, ast->line, ast->column, true);
		}

		//? Next, optimize the expression.
		lmk_opt_optimizeExpression(this, parser, value);

		//* Get the data type.
		LmkAst* type = lmk_getDataType(this, parser, value);

		//? If this is not defined.
		if(is_undefined(type)) {
			__lmkPrintError(value->source, "Unexpected return value. Cannot designate type.", value->line, value->column, true);
		}

		//? If this return type does not match the one we want to see...
		if(!lmk_str_equals(type->alias, typename)) {
			char buffer[512];
			snprintf(buffer, 512, "Unexpected return value. Expected the value to be of the type '%s' but found '%s'. The problem might be a required generic upcast or downcast.", lmk_str_toCString(typename), lmk_str_toCString(type->alias));
			__lmkPrintError(value->source, buffer, value->line, value->column, true);
		}
	}
}

static inline void lmk_opt_optimizeDelete(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	LmkStatement* directive = ast->value.asDirective;

	// This value sha...
	LmkAst* value = directive->arg1;

	//? If this is not defined...
	if(is_undefined(value)) {
		__lmkPrintError(ast->source, "Cannot have a delete expression without a value.", ast->line, ast->column, true);
	}

	// Let us retrieve the function it comes from.
	LmkAst* fn = lmk_ast_getParentFunction(ast);

	//? If this is not defined...
	if(is_undefined(fn)) {
		__lmkPrintError(ast->source, "Cannot have a delete expression outside of a function.", ast->line, ast->column, true);
	}

	//? Next, optimize the expression.
	lmk_opt_optimizeExpression(this, parser, value);

	//* Get the data type.
	LmkAst* type = lmk_getDataType(this, parser, value);

	//? If this is not defined.
	if(is_undefined(type)) {
		__lmkPrintError(value->source, "Unexpected delete value. Cannot designate type.", value->line, value->column, true);
	}

	//? If the type is scalar during runtime...
	if(lmk_isNumberType(type) || type->type == AST_EnumDeclaration) {
		char buffer[512];
		snprintf(buffer, 512, "The type '%s' is a scalar type. Cannot delete this variable.", lmk_str_toCString(type->alias));
		__lmkPrintError(value->source, buffer, value->line, value->column, true);
	}

	//? If this has a functional type.
	if(type->type == AST_FunctionalType || type->type == AST_TupleType) {
		char buffer[512];
		snprintf(buffer, 512, "The type '%s' is a functional or tuple type. Cannot delete this variable.", lmk_str_toCString(type->alias));
		__lmkPrintError(value->source, buffer, value->line, value->column, true);
	}
}

static inline void lmk_opt_optimizeStatement(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	//? If this is a conditional control structure...
	if(ast->type == AST_If || ast->type == AST_When || ast->type == AST_While) {
		// Fetch the conditional expression.
		LmkIf* conditional = ast->value.asIf;

		// Optimize the condition first.
		lmk_opt_optimizeExpression(this, parser, conditional->condition);
	
		// Get the typename
		LmkString* typename = lmk_getTypename(this, parser, conditional->condition);

		//? If this is not a boolean.
		if(!str_equals(typename, "std::lmk::base::boolean")) {
			char buffer[512];
			snprintf(buffer, 512, "Unexpected type for the condition of a conditional control structure. Expected 'std::lmk::base::boolean' but found '%s'\n", lmk_str_toCString(typename));
			__lmkPrintError(ast->source, buffer, ast->line, ast->column, true);
		}

		// These are our children.
		for(int i = 0; i < conditional->children->length; i++) {
			// Get the single expression in here.
			LmkAst* child = lmk_vec_itemAt(conditional->children, i);

			// After that, we optimize it.
			lmk_opt_optimizeStatement(this, parser, child);
		}

		// If this has an else branch...
		if(is_not_undefined(conditional->elseBranch)) {
			lmk_opt_optimizeStatement(this, parser, conditional->elseBranch);
		}
	}

	//? If this is an unconditional control structure...
	else if(ast->type == AST_Else || ast->type == AST_When || ast->type == AST_Forever || ast->type == AST_While) {
		// These are our children.
		for(int i = 0; i < ast->value.children->length; i++) {
			// Get the single expression in here.
			LmkAst* child = lmk_vec_itemAt(ast->value.children, i);

			// After that, we optimize it.
			lmk_opt_optimizeStatement(this, parser, child);
		}
	}

	//? If this is a variable declaration..
	else if(ast->type == AST_VariableDeclaration) {
		lmk_opt_optimizeVariableDeclaration(this, parser, ast);
	}

	//? If this is a directive...
	else if(ast->type == AST_Directive) {
		// Extract the directive first.
		LmkStatement* directive = ast->value.asDirective;

		//? If this is a return directive.
		if(directive->dir == ASTDirective_Return) {
			lmk_opt_optimizeReturn(this, parser, ast);
		}

		//? For now, we do nothing.
		else {}
	}

	//? If this is something else, just optimize it as an expression. The function would do the rest.
	else {
		lmk_opt_optimizeExpression(this, parser, ast);
	}
}

inline static LmkTemplate* lmk_template_init() {
	LmkTemplate* template = lmk_alloc_alloc(__arena, sizeof(LmkTemplate));
	template->isDeclaration = true;
	template->list = lmk_vec_init(TypePointer);
	template->unsatisfiedEntries = 0;
	template->value = lmk_str_init(null, true);
	return template;
}

static inline
LmkAst* lmk_opt_matchFunctionInNamespace(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ns, LmkFunctionId* id) {
	// Retrieve the value as a namespace.
	LmkNamespace* namespace = ns->value.asNamespace;

	// This the list of children.
	Vec(LmkAst*)* children = namespace->children;

	// This is fair enough.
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

	// Return null otherwise.
	return null;
}

static inline
void lmk_ast_setDataType(LmkAst* this, LmkAst* type) {
	if(is_undefined(this)) {
		return;
	}

	else if(this->type == AST_Identifier) {
		this->value.asIdentifier->typeClass = type;
		this->value.asIdentifier->typename = type->alias;
	}

	else if(this->type == AST_FunctionCall) {
		this->value.asFunctionCall->returnType = type;
		this->value.asFunctionCall->typename = type->alias;
	}

	else if(this->type == AST_Expression || this->type == AST_StaticReference || this->type == AST_ObjectReference) {
		this->value.asExpression->typeClass = type;
		this->value.asExpression->typename = type->alias;
		this->value.asExpression->type = ValueType_Concrete;
	}

	else {
		this->value.asValue->typeClass = type;
		this->value.asValue->typename = type->alias;
	}
}

void lmk_opt_fixFunctionCall(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	LmkFunctionCall* fnCall = ast->value.asFunctionCall;
	LmkFunctionId* fnId = fnCall->id;
	Vec(LmkAst*)* args = fnId->params;

	// First, create a new signature.
	fnId->signature = lmk_str_init("fn(", true);

	// Next, we iterate on every argument inside the function call.
	for(int i = 0; i < args->length; i++) {
		// Get this argument.
		LmkAst* argument = lmk_vec_itemAt(args, i);

		// If this is mutable...
		if((argument->flags & ASTFlag_Mutable) == ASTFlag_Mutable) {
			lmk_str_push(fnId->signature, "mut ");
		}

		// Fix the argument.
		lmk_opt_optimizeExpression(this, parser, argument);

		// Extract the real argument.
		LmkAst* arg = argument->value.asArgument;

		//? If the argument was kind of a reference thing...
		if((argument->flags & ASTFlag_Reference) == ASTFlag_Reference) {
			LmkAst* ref = lmk_parser_getClassDeclaration(parser, argument->context, str_clone("Ref"));
			LmkAst* type = lmk_getDataType(this, parser, arg);

			//? If this is a wrong kind of literal.
			if(
				arg->resolvedType == AST_IntLiteral || 
				arg->resolvedType == AST_FloatLiteral || 
				arg->resolvedType == AST_NullLiteral ||
				arg->resolvedType == AST_LongLiteral ||
				arg->resolvedType == AST_StringLiteral ||
				arg->resolvedType == AST_TupleLiteral ||
				arg->resolvedType == AST_FunctionCall
			) {
				__lmkPrintError(parser->file, "You cannot pass this by reference.", arg->line, arg->column, true);
			}

			//? If we could not find the right reference...
			if(is_undefined(ref)) {
				__lmkPrintError(parser->file, "Trust me bro, you cannot pass by reference when the reference class does not exist. Bakattare!!!", argument->line, argument->column, true);
			}

			//? If this is the wrong kind of something...
			if(type->type == AST_TupleType || type->type == AST_FunctionalType) {
				__lmkPrintError(parser->file, "You cannot pass this by reference.", argument->line, argument->column, true);
			}

			// Type 
			LmkString* typeId = lmk_str_init("Ref", true);
			LmkTemplate* template = lmk_template_init();
			template->isDeclaration = false;

			//
			lmk_vec_push(template->list, type);
			lmk_str_push_char(template->value, '<');
			lmk_str_pushString(template->value, type->alias);
			lmk_str_push_char(template->value, '>');
			lmk_str_pushString(typeId, template->value);

			// Keep out what we found.
			LmkAst* found = lmk_parser_getSymbol(parser, ref->context, typeId);

			//? If we could not find this.
			if(is_undefined(found)) {
				// Make it ourselves...
				found = lmk_parser_substituteTypeTemplate(parser, ref->context, ref, template);
			}

			//? Switch up the data type.
			lmk_ast_setDataType(arg, found);
		}

		// Append the typename of this expression to our signature.
		lmk_str_pushString(fnId->signature, lmk_getTypename(this, parser, argument));

		//? If we are not at the end of the arguments, append a comma
		if(i != args->length - 1) {
			lmk_str_push(fnId->signature, ", ");
		}
	}

	// Push the final closing parenthesis.
	lmk_str_push_char(fnId->signature, ')');
}

LmkAst* lmk_opt_matchPureFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast, LmkFunctionId* id) {
	//? If this is not a function declaration
	if(ast->type != AST_FunctionDeclaration) {
		return null; // Fail.
	}

	// Let's get this function out.
	LmkFunction* fn = ast->value.asFunction;
	LmkAst* found = null;

	//? If one of them has a template yet the other does not....
	if(is_not_undefined(id->template) && is_undefined(fn->template)) {
		return null;
	}

	//? If this function is generic...
	if(is_not_undefined(fn->template)) {

		//? If this is not what we were looking for...
		if(is_undefined(id->template)) {
			return null;
		}

		//* Let's try looking for this one.
		LmkString* lookingFor = lmk_str_init(null, true);
		lmk_str_pushString(lookingFor, id->tag);
		lmk_str_pushString(lookingFor, id->template->value);

		//* Let's check out what we are looking for.
		found = lmk_ast_getChild(ast->context, lookingFor, false);

		//* If this is not undefined...
		if(is_not_undefined(found)) {
			return found;
		}

		//* Else, let's try generic substitution.
		found = lmk_parser_substituteTypeTemplate(parser, ast->context, ast, id->template);

		//* This is the new function.
		fn = found->value.asFunction;

		//? If the signatures of these functions do not match...
		if(!lmk_str_equals(fn->signature, id->signature)) {
			return null;
		}
	}

	//? If this is not a generic function...
	else {
		//? If the signatures of these functions do not match...
		if(!lmk_str_equals(fn->signature, id->signature)) {
			return null;
		}

		//? So they match, you can return this then.
		found = ast;
	}

	// Return whatever we have found.
	return found;
}

LmkAst* lmk_opt_matchVariadicFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast, LmkFunctionId* id) {	
	//? If this is not a function declaration
	if(ast->type != AST_VariableDeclaration && ast->type != AST_Identifier) {
		return null; // Fail.
	}

	// First, we check the type.
	LmkAst* type = lmk_getDataType(this, parser, ast);

	// This is fair.
	if(is_undefined(type) || type->resolvedType != AST_FunctionalType) {
		return null;
	}

	// Let's do this.
	if(!lmk_str_equals(id->signature, type->alias) && !lmk_str_equals(id->signature, type->value.asFunctionalType->signature)) {
		return null;
	}

	//? So they match, you can return this then.
	return ast;
}

LmkAst* lmk_opt_matchConstructorFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast, LmkFunctionId* id) {
	//* First, we check this one out.
	LmkAst* class = ast;

	//? If this is a generic class...
	if(is_not_undefined(class->value.asClass->template)) {
		if(is_undefined(id->template)) {
			char buffer[512];
			snprintf(buffer, 512, "Cannot construct a generic type without the type arguments. Note, the type in question is '%s' and it expects %d type argument(s). If you must construct it without any arguments, you can use the 'std::lmk::base::any' type to populate the arguments.", ast->alias->raw, ast->value.asClass->template->unsatisfiedEntries);
			__lmkPrintError(ast->source, buffer, ast->line, ast->column, true);
		}

		LmkString* lookingFor = lmk_str_init(null, true);
		lmk_str_pushString(lookingFor, class->id);
		lmk_str_pushString(lookingFor, id->template->value);

		// Now... we try to find this in the context of the original AST...
		class = lmk_ast_getChild(class->context, lookingFor, false);
		id->template->list->cursor = 0;

		//? If this is a constructor call that happened because of the Self keyword...
		if(id->constructor) {
			class = lmk_parser_getParentClass(parser, ast); // Retrieve the parent class.
		}

		//? If this was not found...
		if(is_undefined(class)) {
			class = lmk_parser_substituteTypeTemplate(parser, ast->parent, ast, id->template);
		}
	}

	// Since what we received was the class...
	LmkClass* theClass = class->value.asClass;

	// Let's get the children of the said class.
	Vec(LmkAst*)* children = theClass->children;

	//* Now... we build the name of the constructor.
	LmkString* value = lmk_str_init("$ctor_", true);
	lmk_str_pushString(value, theClass->tag);

	//? If we find anything that matches this identifier...
	for(int i = 0; i < children->length; i++) {
		// The current child of this class we are looking at.
		LmkAst* child = lmk_vec_itemAt(children, i);

		// If this is not a function declaration, move along!!!
		if(child->type != AST_FunctionDeclaration) {
			continue;
		}

		// Extract the function here...
		LmkFunction* fn = child->value.asFunction;

		//? If this matches the constructor we are looking for...
		if(lmk_str_equals(child->id, value) && lmk_str_equals(fn->signature, id->signature)) {
			return child;
		}
	}

	//* Since we found nothing, return null.
	return null;
}

void lmk_opt_optimizeFunctionCall(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	// First, fix the function call.
	lmk_opt_fixFunctionCall(this, parser, ast);

	// Retrieve the function call attributes.
	LmkFunctionCall* fnCall = ast->value.asFunctionCall;
	LmkFunctionId* fnId = fnCall->id;

	// The function declaration that this function call was made in.
	LmkAst* parentFunction = lmk_ast_getParentFunction(ast);

	//? If this is not yet defined.
	if(is_undefined(parentFunction)) {
		// We start looking for the parent.
		parentFunction = ast->parent;

		while(is_not_undefined(parentFunction) && parentFunction->type != AST_Identifier)
			parentFunction = parentFunction->parent;

		//? If we found the parent function as a value function...
		if(is_not_undefined(parentFunction) && parentFunction->value.asIdentifier->type == ValueType_Functional) {
			parentFunction = parentFunction->value.asIdentifier->tagged;
		}

		//? If we did not...
		else {
			parentFunction = null; // Then we found nothing at all.
		}
	}

	//? If this is not inside of a function declaration...
	if(is_undefined(parentFunction)) {
		__lmkPrintError(ast->source, "A function call cannot be outside the body of a function. This version of the Landmark compiler does not have support for top-level function declarations.", ast->line, ast->column, true);
	}

	//? Try looking for this in its current scope...
	LmkAst* usedParent = ast->parent;

	while(
		is_not_undefined(usedParent) && usedParent->type != AST_Identifier && 
		usedParent->type != AST_FunctionDeclaration && usedParent->type != AST_If && 
		usedParent->type != AST_While && usedParent->type != AST_Else 
		&& usedParent->type != AST_When && usedParent->type != AST_Forever
	) {
		usedParent = usedParent->parent;
	}

	LmkAst* found = lmk_ast_getChild(usedParent, fnId->tag, true);

	// If we find this...
	if(is_not_undefined(found)) {
		LmkAst* older = found;

		// This is fine.
		found = lmk_opt_matchPureFunction(this, parser, older, fnId);

		// If this does not particularly tally...
		if(is_not_undefined(found)) {
			fnCall->parent = found;
			fnCall->returnType = found->value.asFunction->returnType;
			fnCall->typename = found->value.asFunction->typename;
			return;
		}

		// Look for it as a variadic function.
		found = lmk_opt_matchVariadicFunction(this, parser, older, fnId);

		// If this does not particularly tally...
		if(is_not_undefined(found)) {
			LmkAst* fnTypeAst = found->value.asValue->typeClass;
			LmkFunctionalType* fnType = fnTypeAst->value.asFunctionalType;
			
			// Assign the right type information.
			fnCall->parent = found;
			fnCall->returnType = fnType->returnType;
			fnCall->typename = fnType->typename;
			return;
		}
	}

	// The namespaces in this parser...
	Vec(LmkAst*)* namespaces = parser->namespaces;

	// Now we iterate on each child in the namespace.
	for(int i = 0; i < namespaces->length; i++) {
		// This is fair enough...
		LmkAst* namespace = lmk_vec_itemAt(namespaces, i);

		// Try looking for this in its source namespace.
		found = lmk_opt_matchFunctionInNamespace(this, parser, namespace, fnId);

		// If we find this...
		if(is_not_undefined(found)) {
			fnCall->parent = found;
			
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
			return;
		}
	}

	// If we did not find this one...
	if(is_undefined(found)) {
		char buffer[512];
		snprintf(buffer, 512, "Unable to locate a function with the identifier '%s' and the signature '%s' at this scope.", lmk_str_toCString(fnId->tag), lmk_str_toCString(fnId->signature));
		__lmkPrintError(ast->source, buffer, ast->line, ast->column, true);
	}
}

LmkAst* lmk_opt_optimizeFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast) {
	LmkFunction* function = ast->value.asFunction;

	//? For each item in this function.
	for(int i = 0; i < function->children->length; i++) {
		//* The current item.
		LmkAst* item = lmk_vec_itemAt(function->children, i);

		//* Optimize this statement.
		lmk_opt_optimizeStatement(this, parser, item);
	}

	// Still return the AST since it is technically what we are optimizing for.
	return ast;
}

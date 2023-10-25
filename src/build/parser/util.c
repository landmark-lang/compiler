#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>

LmkFunctionId* lmk_parser_parseFunctionId(LmkParser* this, LmkAst* context) {
	LmkFunctionId* fnId = lmk_alloc_alloc(__arena, sizeof(LmkFunctionId));
	fnId->full = lmk_str_init(null, true);
	fnId->signature = lmk_str_init("fn", true);
	fnId->template = null;
	fnId->params = lmk_vec_init(TypePointer); 

	// Next, we should try doing something interesting.
	LmkToken* token = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of this function");

	//* The tag of this function is the identifier of this function.
	fnId->tag = token->value;
	lmk_str_pushString(fnId->full, token->value);

	//* Check out what comes next.
	token = lmk_parser_peek(this, 0);

	//? If this is a template...
	if(token->type == TokenLesser) {
		//* Parse the template and then drop it in there.
		fnId->template = lmk_parser_parseTemplateUtilization(this, context);

		// Push the template's raw value too.
		lmk_str_pushString(fnId->full, fnId->template->value);
	}

	//! Next, eat the left parenthesis.
	lmk_parser_eat(this, TokenLParen, "the left parenthesis '(' that starts the list of arguments for this functional identifier");
	lmk_str_push_char(fnId->signature, '('); // Push the left parenthesis there.

	//* Look at the token that comes next.
	token = lmk_parser_peek(this, 0);

	//? While this is not the end of the argument list.
	while(token->type != TokenRParen) {
		int flags = 0;

		//? If this was declared nullable...
		if(token->type == TokenQuestionMark) {
			flags |= ASTFlag_Nullable;

			// Eat the mutable token
			lmk_parser_eat(this, TokenQuestionMark, "???");

			// Advance.
			token = lmk_parser_peek(this, 0);
		}

		// This is fine.
		if(token->type == TokenMutable) {
			// First, eat the mutable token.
			lmk_parser_eat(this, TokenMutable, "Failed to eat `mut` keyword in '" __FILE__ "'. Fix this.");

			// Next, is to add the mut keyword to the signature of the function.
			lmk_str_push(fnId->signature, "mut ");

			//* This is now mutable.
			flags = ASTFlag_Mutable;
		}

		// Initialize the AST of the function parameter.
		LmkAst* param = lmk_parser_parseExpression(this, context);
		param->flags = flags;

		// We append this lad.
		if(param->resolvedType == AST_Expression) {
			lmk_str_pushString(fnId->signature, param->value.asExpression->typename);
		}

		else if(param->resolvedType == AST_Identifier) {
			lmk_str_pushString(fnId->signature, param->value.tagged->value.asValue->typename);
		}

		else if(param->resolvedType == AST_FunctionDeclaration) {
			lmk_str_pushString(fnId->signature, param->value.asFunction->typename);
		}

		else if(param->resolvedType == AST_TupleLiteral) {
			lmk_str_pushString(fnId->signature, param->alias);
		}

		else {
			printf("Cause: %d\n", param->resolvedType);
			__lmkPrintError(this->file, "You did not account for this type.", param->line, param->column, true);
		}

		// Put this parameter together with the rest.
		lmk_vec_push(fnId->params, param);

		// Look at what comes next.
		token = lmk_parser_peek(this, 0);

		// If what comes next is not the closing parenthesis.
		if(token->type != TokenRParen) {
			//! Eat what we expect to be a comma.
			lmk_parser_eat(this, TokenComma, "a comma ',' to separate the list of arguments inside of this functional identifier");
			
			// Append the comma to our signature.
			lmk_str_push(fnId->signature, ", ");

			// Look forward once more.
			token = lmk_parser_peek(this, 0);
		}
	}

	// Eat the closing parenthesis.
	lmk_parser_eat(this, TokenRParen, "the right parenthesis ')' that ends the list of arguments for this functional identifier");

	// Push the closing parenthesis.
	lmk_str_push_char(fnId->signature, ')'); // Push the closing parenthesis here.

	// Next, append the signature to the full function.
	LmkString* parametric = lmk_str_substring(fnId->signature, lmk_str_firstIndexOf(fnId->signature, str_clone("(")), -1);
	printf("Parametric: %s\n (from %s on line %d)", parametric->raw, __FILE__, __LINE__);
	lmk_str_pushString(fnId->full, parametric); // Now you can leave.

	// Return this as is.
	return fnId;
}

static inline 
LmkAst* lmk_parserUtil_returnClassOrError(LmkParser* this, LmkAst* ast) {
	if(ast->type != AST_ClassDeclaration && ast->type != AST_BaseDeclaration && ast->type != AST_EnumDeclaration) {
		char buffer[1024];
		snprintf(buffer, 1024, "The identifier '%s' does not denote the name of a type. A valid type identifier must be a class or enum and cannot be a base, or attribute. It might also be a functional identifier or a tuple identifier.", ast->id->raw);
		__lmkPrintError(this->file, buffer, ast->line, ast->column, true);
	}

	return ast;
}

LmkAst* lmk_parser_parseTupleAsType(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_eat(this, TokenTuple, "the 'tuple' keyword to mark the start of this tuple type.");

	// Eat the AST.
	LmkAst* ast = lmk_ast_init(AST_TupleType, context, token->line, token->column, context->source);

	// At this point... it is time to begin parsing the functional type.
	lmk_parser_eat(this, TokenLParen, "the left parenthesis '(' that starts the list of arguments for this tuple type");
	lmk_str_push_char(ast->alias, '('); // Push the left parenthesis there.

	//* Look at the token that comes next.
	token = lmk_parser_peek(this, 0);

	//? While this is not the end of the argument list.
	while(token->type != TokenRParen) {
		// Initialize the AST of the function parameter.
		LmkAst* param = lmk_parser_parseTypeIdentifier(this, context);

		// We append this lad.
		lmk_str_pushString(ast->alias, param->alias);

		// Look at what comes next.
		token = lmk_parser_peek(this, 0);

		// If what comes next is not the closing parenthesis.
		if(token->type != TokenRParen) {
			//! Eat what we expect to be a comma.
			lmk_parser_eat(this, TokenComma, "a comma ',' to separate the list of arguments inside of this tuple type");
			
			// Append the comma to our signature.
			lmk_str_push(ast->alias, ", ");

			// Look forward once more.
			token = lmk_parser_peek(this, 0);
		}
	}

	// Eat the closing parenthesis.
	lmk_parser_eat(this, TokenRParen, "the right parenthesis ')' that ends the list of arguments for this tuple type");

	// Push the closing parenthesis.
	lmk_str_push_char(ast->alias, ')'); // Push the closing parenthesis here.

	//* Insert this type to the type table
	lmk_table_insert(__compiler->typeData, ast->alias, TypeInt, (LmkMapValue) {.as_int = __compiler->types++});

	// Return this AST
	return ast;
}

LmkAst* lmk_parser_getClassDeclaration(LmkParser* this, LmkAst* context, LmkString* id) {
	if(is_undefined(context)) {
		LmkToken* token = lmk_parser_peek(this, -1);
		__lmkPrintError(this->file, "Attempted to find a class declaration from a null context.", token->line, token->column, true);
	}

	//* First, look inside the context of the calling AST.
	LmkAst* ast = lmk_parser_getSymbol(this, context, id);

	// This is fair enough.
	if(is_not_undefined(ast)) {
		// If this is a namespace, return this one as is.
		if(ast->type == AST_Namespace) {
			return ast;
		}

		return lmk_parserUtil_returnClassOrError(this, ast);		
	}

	return ast;
}

LmkAst* lmk_parser_parseTypeIdentifier(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this is a tuple type identifier...
	if(token->type == TokenTuple) {
		return lmk_parser_parseTupleAsType(this, context);
	}

	else if(token->type == TokenFunction) {
		return lmk_parser_parseFunctionalType(this, context);
	}

	else if(token->type == TokenSelf) {
		return lmk_parser_getParentClass(this, context);
	}

	else if(token->type == TokenIdentifier) {
		token = lmk_parser_eat(this, TokenIdentifier, "an identifier while parsing a type identifier.");

		// Get the parent class.
		LmkAst* class = lmk_parser_getParentClass(this, context);

		if(is_not_undefined(class) && is_not_undefined(class->value.asClass->template)) {
			// Scan through it.
			LmkAst* type = lmk_parser_getGenericType(this, class, token->value);

			// If this is found.
			if(is_not_undefined(type)) {
				return type;
			}
		}

		// Then get the declaration of the class.
		class = lmk_parser_getClassDeclaration(this, context, token->value);

		// This is not funny at all.
		if(is_undefined(class)) {
			char buffer[1024];
			snprintf(buffer, 1024, "The identifier '%s' does not denote a type. This means that this identifier does not match any class or enum declared at this scope", token->value->raw);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
			return null;
		}

		// Look at what we have on top.
		token = lmk_parser_peek(this, 0);

		// If this is a static reference...
		if(token->type == TokenStaticReference) {
			// Eat the static reference token.
			lmk_parser_eat(this, TokenStaticReference, "unable to eat '::' from " __FILE__);

			// Point this to the namespace in question.
			LmkAst* namespace = class;

			// If this does not happen to be a namespace...
			if(namespace->type  != AST_Namespace) {	
				char buffer[1024];
				snprintf(buffer, 1024, "The identifier '%s' does not denote a namespace alias at this scope. Please check again to see if this did happen or not.", token->value->raw);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// Look forward again.
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier to denote the name of the type to extract from the namespace in question");

			// Then class becomes what we try to find within the corresponding namespace.
			class = lmk_ast_getChild(namespace, token->value, false);

			// Next, we do this if we fail to even find something.
			if(is_undefined(class)) {
				char buffer[1024];
				snprintf(buffer, 1024, "Unexpected identifier '%s'. There is no symbol defined in the context '%s' with that identifier that denotes a type.", lmk_str_toCString(token->value), namespace->alias->raw);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
				return null;
			}

			// Look forward again to synchronize the state of this parser.
			token = lmk_parser_peek(this, 0);
		}

		// If this suggests a template type...
		if(token->type == TokenLesser) {
			// First, parse the template we use for this generic type.
			LmkTemplate* substitute = lmk_parser_parseTemplateUtilization(this, context);

			//? Next, after parsing the substitute template, we check to see if this is a generic type.
			if(is_undefined(class->value.asClass->template)) {
				char buffer[1024];
				sprintf(buffer, "The type '%s' is not a generic type and we found a template utilization here. If a class was not explicitly declared to have templates of its own, it cannot be used like as if it had any.", lmk_str_toCString(class->alias));
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
				return null;
			}

			//? Now that we know this is a generic type, we confirm the number of arguments
			if(substitute->list->length != class->value.asClass->template->list->length) {
				char buffer[1024];
				sprintf(buffer, "Unexpected number of type templates. Expected '%ld' but got '%ld'", class->value.asClass->template->list->length, substitute->list->length);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// Let's build a possible identifier for this type so we can look for it to check if it already exists.
			LmkString* lookingFor = lmk_str_init(null, true);
			lmk_str_pushString(lookingFor, class->id);
			lmk_str_pushString(lookingFor, substitute->value);

			// Look up this generic type.
			LmkAst* found = lmk_ast_getChild(class->context, lookingFor, false);

			//? If we found this guy
			if(is_not_undefined(found)) {
				return found;
			}

			//* Since we did not find any existing declaration, how about we create a new type after substituting all the generics?
			else {
				return lmk_parser_substituteTypeTemplate(this, context, class, substitute);
			}
		}

		else 
			return class;
	}

	else {
		char buffer[1024];
		snprintf(buffer, 1024, "Unexpected token %s", token->value->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	return null;
}

LmkAst* lmk_parser_getFunctionById(LmkParser* this, LmkAst* context, LmkFunctionId* fnId) {
	//* First, look inside the context of the calling AST.
	LmkAst* ast = lmk_ast_getFunctionById(context, fnId, true);

	if(is_not_undefined(ast) && ast->type == AST_FunctionDeclaration) {
		return ast;
	}

	// Return null because we have not found anything yet.
	for(LmkAst* namespace = lmk_vec_next(this->namespaces); is_not_undefined(namespace); namespace = lmk_vec_next(this->namespaces)) {
		// First, find the child.
		ast = lmk_ast_getFunctionById(namespace, fnId, true);

		// If this child is found.
		if(is_not_undefined(ast) && ast->type == AST_FunctionDeclaration) {
			return ast;
		}
	}

	return null;
}

LmkAst* lmk_parser_getParentFunction(LmkParser* this, LmkAst* context) {
	LmkAst* ast = context;

	// While this is not yet a namespace.
	while(is_not_undefined(ast) && ast->type != AST_FunctionDeclaration) {
		// Move upward.
		ast = ast->context;
	}

	// Just return this anyhow.
	return ast;
}

LmkAst* lmk_parser_getParentClass(LmkParser* this, LmkAst* context) {
	LmkAst* ast = context;

	// While this is not yet a namespace.
	while(
		is_not_undefined(ast) && ast->type != AST_ClassDeclaration && 
		ast->type != AST_BaseDeclaration && ast->type != AST_AttributeDeclaration 
		&& ast->type != AST_EnumDeclaration
	) {
		// Move upward.
		ast = ast->context;
	}

	return ast;
}

LmkAst* lmk_parser_getParentNamespace(LmkParser* this, LmkAst* context) {
	LmkAst* ast = context;

	// While this is not yet a namespace.
	while(is_not_undefined(ast) && ast->type != AST_Namespace) {
		// Move upward.
		ast = ast->context;
	}

	// Just return this anyhow.
	return ast;
}

LmkAst* lmk_parser_buildIdentifierFor(LmkParser* this, LmkAst* context, LmkAst* value) {
	LmkToken* token = lmk_parser_peek(this, -1);

	// Make the identifier.
	LmkAst* ast = lmk_ast_init(AST_Identifier, context, token->line, token->column, context->source);
	ast->flags = value->flags;
	ast->scope = value->scope;
	ast->attributes = value->attributes;

	// Now move forward.
	if(value->resolvedType == AST_Identifier) {
		ast->value.tagged = value->value.tagged;
	}

	else {
		ast->value.tagged = value;
	}

	// Return this identifier.
	return ast;
}

LmkAst* lmk_parser_makeDirectiveStatement(LmkParser* this, LmkAst* context, LmkDirective directive, LmkAst* value, LmkAst* value2) {
	LmkToken* token = lmk_parser_peek(this, -1);

	LmkAst* ast = lmk_ast_init(AST_Directive, context, token->line, token->column, context->source);
	ast->value.asDirective->dir = directive;
	ast->value.asDirective->arg1 = value;
	ast->value.asDirective->arg2 = value2;

	// This is fine.
	return ast;
}

LmkAst* lmk_parser_getSymbol(LmkParser* this, LmkAst* context, LmkString* id) {
	LmkAst* result = lmk_ast_getChild(context, id, true);
	LmkAst* namespace = lmk_parser_getParentNamespace(this, context);

	if(is_not_undefined(result)) {
		goto ending;
	}

	// Return null because we have not found anything yet.
	for(LmkAst* namespace = lmk_vec_next(this->namespaces); is_not_undefined(namespace); namespace = lmk_vec_next(this->namespaces)) {
		// First, find the child.
		result = lmk_ast_getChild(namespace, id, true);

		// If this child is found.
		if(is_not_undefined(result)) {
			goto ending;
		}
	}

	ending:
	if(is_not_undefined(result) && result->type != AST_Namespace && result->flags & ASTFlag_Static) {
		if((result->scope & ASTScope_Internal) 
			&& !lmk_str_equals(namespace->alias, result->context->alias)) {
			char buffer[1024];
			sprintf(buffer, "The namespace '%s' has no static member named '%s'. This might be because the namespace either contains no such definitions or this member is private. Are you a Pervert? 👀", lmk_str_toCString(namespace->alias), lmk_str_toCString(result->id));
			printf("Failed: '%c%c' && ('%s' === '%s') from  %s\n",
				result->scope & ASTScope_Internal ? 'i' : result->scope & ASTScope_Declared ? 'd' : '?',
				result->scope & ASTScope_Public ? 'p' : result->scope & ASTScope_Classified ? 'c' : result->scope & ASTScope_Exclusive ? 'e' : '?',
				lmk_str_toCString(result->context->alias), lmk_str_toCString(namespace->alias), lmk_str_toCString(result->alias)
			);
			LmkToken* token = lmk_parser_peek(this, 0);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}
	}

	// This is beautiful.
	this->namespaces->cursor = 0; // Reset the cursor.
	return result;
}

LmkAst* lmk_parser_buildExpression(LmkParser* this, LmkAst* context, LmkOp op, LmkAst* lhs, LmkAst* rhs) {
	LmkAst* ast = lmk_ast_init(AST_Expression, context, lhs->line, lhs->column, context->source);
	ast->symbolType = ASTSymbol_Expression;
	LmkExpression* expr = ast->value.asExpression;

	// Set the expression parameters.
	expr->lhs = lhs;
	expr->rhs = rhs;
	expr->op  = op;

	// Return this expression.
	return ast;
}

void lmk_parser_setAliasFromContext(LmkParser* this, LmkAst* context, LmkAst* symbol) {
	// First, set up the value for this.
	LmkString* value = lmk_str_init(null, true);
	boolean isClassType = context-> type == AST_ClassDeclaration || context->type == AST_AttributeDeclaration ||
		context->type == AST_BaseDeclaration || context->type == AST_EnumDeclaration;

	// If this comes from a class-like structure and the symbol is not static
	if(isClassType && !(symbol->flags & ASTFlag_Static)) {
		lmk_str_pushString(value, context->alias);
		lmk_str_push_char(value, '.'); // Push the dot operator.
	}

	else if(isClassType || context->type == AST_Namespace) {
		lmk_str_pushString(value, context->alias);
		lmk_str_push(value, "::"); // Push the static operator. 
	}

	else {
		lmk_str_push_char(value, '@'); // Push the distance first.
	}

	// Push the string.
	lmk_str_pushString(value, symbol->id); // Push the identifier next.

	// This is now the alias for this symbol.
	symbol->alias = value;
}
#include <lmc/parser.h>
#include <lmk/console.h>
#include <lmc/build.h>

static LmkAst* lmk_createTemplateForType(LmkToken* token, LmkAst* key, LmkAst* value) {
	LmkAst* templateGroup = lmk_ast_init(LmkAstType_TemplateDefinition);
	templateGroup->line = token->line;
	templateGroup->column = token->column;
	templateGroup->mutable = true;
	templateGroup->children = lmk_vec_init(TypePointer);
	templateGroup->children->mutable = true;
	templateGroup->id = str_clone("$templateGroup");


	// Now, let' take the key-value pairs.
	if(is_not_undefined(key)) {
		lmk_ast_addChild(templateGroup, key);
	}

	if(is_not_undefined(value)) {
		lmk_ast_addChild(templateGroup, value);
	}

	// Return this template group
	return templateGroup; // This is the template you are to use.
}

static LmkAst* lmk_findLoopById(LmkAst* context, LmkString* id) {
	LmkAst* child = context;

	while(is_not_undefined(child)) {
		if((lmk_str_equals(child->id, id) || str_equals(id, "**")) && (child->type == LmkAstType_While || child->type == LmkAstType_Forever)) {
			return child;
		}

		// Keep sweeping up.
		child = child->context;
	}

	return null;
}

LmkAst* lmk_parser_parseFunctionCall(LmkParser* this, LmkAst* context) {
	// This is fair enough.
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* class;

	// The string where we keep the identifier of the 
	LmkString* uniqueID = lmk_str_init(null, true);
	boolean templated = false, canTemplate = true;

	// Create the AST.
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionCall);

	if(token->type == TokenSelf) {
		// This is fair.
		class = lmk_getParentClass(this, context);

		// If this class has a template
		if(is_not_undefined(class->template)) {
			// Push this to the top of the unique ID.
			lmk_str_pushString(uniqueID, class->id);
			lmk_str_pushString(uniqueID, class->template->raw);
			templated = true;
		}

		else {
			// Push this to the top of the unique ID.
			lmk_str_pushString(uniqueID, class->id);
		}


		// Push the opening parenthesis to the... string.
		ast->raw = lmk_str_cloneString(uniqueID);
		canTemplate = false;
	}

	else {
		class = lmk_getClassDeclaration(this, context, token->value);

		// Push this to the top of the unique ID.
		lmk_str_pushString(uniqueID, token->value);

		// Push the opening parenthesis to the... string.
		ast->raw = lmk_str_cloneString(uniqueID);
	}

	// For now we do not care if it is null or not. We just do it.
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->context = context;
	ast->raw = lmk_str_cloneString(token->value);
	ast->lhs = lmk_ast_init(LmkAstType_Parametric);
	ast->lhs->line = token->line;
	ast->lhs->column = token->column;
	ast->lhs->mutable = false;
	ast->lhs->id = str_clone("$functionArgs");
	ast->lhs->context = ast;
	ast->lhs->children = lmk_vec_init(TypePointer);
	ast->lhs->children->mutable = true;

	// Now... we eat the identifier.
	if(token->type == TokenSelf) {
		lmk_parser_eat(this, TokenSelf, "???");
	}

	else {
		lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the unique name of this identifier.");
	}

	// Move forward.
	token = lmk_parser_peek(this, 0);

	// If we have found a less than symbol...
	if(token->type == TokenLesser && canTemplate) {
		LmkAst* template = lmk_parser_parseTemplateUtilization(this, context);
		ast->template = template;

		// If this is not templated...
		if(!templated) { // Then go ahead to do this already now.
			lmk_str_pushString(uniqueID, template->raw);
		}

		// Look for the class specified using the template type.
		class = lmk_getClassDeclaration(this, context, uniqueID);
	}

	// Push the opening parenthesis to the... string.// Concatenate this to this one.
	lmk_str_push_char(uniqueID, '(');
	
	// This is fair.
	lmk_parser_eat(this, TokenLParen, "left parenthesis '(' to start the list of arguments.");
	token = lmk_parser_peek(this, 0);

	// While this is not the end of the road
	while(token->type != TokenRParen) {
		uint32_t flags = 0;

		// if this token is the mut keyword.
		if(token->type == TokenMutable) {
			// Push the mutable keyword and one space to the identifier.
			lmk_str_push(uniqueID, "mut ");

			// Eat the mutable token
			lmk_parser_eat(this, TokenMutable, "???");

			// Make the parameter mutable.
			flags |= LmkAstFlag_Mutable;

			// Advance token to the next string.
			token = lmk_parser_peek(this, 0);
		}

		// If this even happens...
		LmkAst* param = lmk_parser_parseExpression(this, context);
		param->flags = flags;

		// If this is not a variable declaration
		if(param->resolvedType != LmkAstType_VariableDeclaration 
			&& param->resolvedType != LmkAstType_Identifier
			&& param->resolvedType != LmkAstType_FunctionCall 
			&& param->resolvedType != LmkAstType_FunctionDeclaration 
			&& param->symbolType != LmkSymbolType_Literal
			&& param->resolvedType != LmkAstType_Expression) {
			__lmkPrintError(this->file, "Invalid parameter value type. Expected a variable, field, function call, or function declaration.", token->line, token->column, true);
		}

		// If this is mutable
		if((flags & TokenMutable) && !(param->flags & TokenMutable)) {
			__lmkPrintError(this->file, "Cannot pass this variable as mutable because it was not declared as mutable", param->line, param->column, true);
		}

		if(is_undefined(param->id)) {
			param->id = str_clone("$functionParam");
		}

		// Now, we get the data type of this lad and push it to the uniqueID
		lmk_str_pushString(uniqueID, param->dataType);

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// If we find a comma...
		if(token->type == TokenComma) {
			// Push the comma too.
			lmk_str_push(uniqueID, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.\n");

			// Move forward and push this to the list of parameters.
			token = lmk_parser_peek(this, 0);
		}

		// This is what we to the top.
		lmk_vec_push(ast->lhs->children, param);
	}

	// This is fine.
	lmk_parser_eat(this, TokenRParen, "a right parenthesis to close the list of arguments");
	lmk_str_push_char(uniqueID, ')');

	// This is your ID
	ast->id = uniqueID;

	// This is moving forward from this
	token = lmk_parser_peek(this,  0);

	// If we find this as a constructor...
	LmkAst* function = lmk_parser_getSymbolById(this, context, uniqueID);

	// If this is undefined...
	if(is_not_undefined(class) && is_undefined(function)) {
		function = lmk_ast_getChildFrom(class, uniqueID);
	}

	// If this is still undefined... look but now we are checking if this is some kind of recursion.
	if(is_undefined(function)) {
		LmkAst* fParent = context;

		while(is_not_undefined(fParent) && fParent->type != LmkAstType_FunctionDeclaration) {
			fParent = fParent->context;

			// If this is not defined
			if(is_undefined(fParent)) {
				__lmkPrintError(this->file, "We could not locate any function that matches this identifier.", token->line, token->column, true);
				return ast;
			}
		}

		if(lmk_str_equals(uniqueID, fParent->id)) {
			function = fParent; // This is what I am talking about.
		}
	}

	// If this is in fact a constructor...
	if(is_undefined(function) && is_not_undefined(class) && class->type == LmkAstType_ClassDefinition) {
		// This should be the function.
		function = lmk_ast_getChildFrom(class, uniqueID);
	}

	// If this is undefined yet again... we look for it by raws... this time.
	if(is_undefined(function)) {
		// Fetch this by its raw identifier...
		function = lmk_parser_getSymbolById(this, context, ast->raw);

		if(is_undefined(function)) {
			function = lmk_parser_getSymbolByRaw(this, context, ast->raw);
		}

		// Now... we got this and found the required 
		if(is_not_undefined(function)) {
			if(function->type == LmkAstType_FunctionDeclaration) {
				// If this has a template...
				if(is_not_undefined(function->template)) {
					function = lmk_parser_substituteForTemplate(this, context, function, ast->template);
				}
			}

			else if(function->typeClass->type == LmkAstType_FunctionalType) {
				// This is not even right...
				LmkString* functionTypeId = lmk_str_init("fn", true);
				lmk_str_pushString(functionTypeId, lmk_str_substring(uniqueID, ast->raw->length, -1));

				// If this is NOT the same thing as the data type in the other place.
				if(!lmk_str_equals(function->dataType, functionTypeId)) {
					function = null; // Yeah then we have not found it.
				}
			}

			else {
				char buffer[1024];
				snprintf(buffer, 1024, "We could not locate any function or constructor defined at this scope with the matching identifier '%s' because the type ID of the value denoted by this identifier is a '%s'", ast->raw->raw, function->typeClass->alias->raw);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}
		}
	}

	// If this function is undefined...
	if(is_undefined(function)) {
		char buffer[1024];
		snprintf(buffer, 1024, "We could not locate any function or constructor defined at this scope with the matching identifier '%s'", uniqueID->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	//If this is an asynchronous function... meaning it is supposed to return a runnable.
	if(function->flags & LmkAstFlag_Async) {
		LmkAst* classType = function->typeClass->type == LmkAstType_FunctionalType ? lmk_getClassDeclaration(this, context, str_clone("fn")) : function->typeClass;

		// Start this first...
		LmkString* fType = lmk_str_init("Runnable<", true);
		lmk_str_pushString(fType, classType->dataType);
		lmk_str_push_char(fType, '>'); // Close it off..

		// If such a class declaration already exists...
		LmkAst* resolved = lmk_getClassDeclaration(this, context, fType);

		// We do this.
		if(is_undefined(resolved)) {
			LmkAst* runnable = lmk_getClassDeclaration(this, context, str_clone("Runnable"));
			resolved = lmk_parser_substituteForTemplate(this, context, runnable, lmk_createTemplateForType(token, classType, null));
			resolved->id = fType;

			// Update the value...
			boolean old = runnable->context->children->mutable;
			runnable->context->children->mutable = true;
			lmk_ast_addChild(runnable->context, resolved);
			runnable->context->children->mutable = old; // Restore it to its previous state.
		}

		// Restore this
		ast->typeClass = resolved;
		ast->dataType = resolved->dataType;
		ast->typeName = resolved->dataType;
	}

	else if(function->flags & LmkAstFlag_AsyncStream) {
		// First, we decide the type class...
		LmkAst* classType = function->typeClass->type == LmkAstType_FunctionalType ? lmk_getClassDeclaration(this, context, str_clone("fn")) : function->typeClass;

		// Start this first...
		LmkString* fType = lmk_str_init("Stream<", true);
		lmk_str_pushString(fType, classType->dataType);
		lmk_str_push_char(fType, '>'); // Close it off..

		// If such a class declaration already exists...
		LmkAst* resolved = lmk_getClassDeclaration(this, context, fType);

		// We do this.
		if(is_undefined(resolved)) {
			LmkAst* streamClass = lmk_getClassDeclaration(this, context, str_clone("Stream"));
			resolved = lmk_parser_substituteForTemplate(this, context, streamClass, lmk_createTemplateForType(token, classType, null));
			resolved->id = fType;

			// Update the value...
			boolean old = streamClass->context->children->mutable;
			streamClass->context->children->mutable = true;
			lmk_ast_addChild(streamClass->context, resolved);
			streamClass->context->children->mutable = old; // Restore it to its previous state.
		}
		
		// Now update them
		ast->typeClass = resolved;
		ast->dataType = resolved->dataType;
		ast->typeName = resolved->dataType;
	}

	// If this is a compute bound asynchronous function that returns a value.
	else if(function->flags & LmkAstFlag_AsyncVoid && !str_equals(function->typeClass->id, "fn")) {
		char buffer[512];
		snprintf(buffer, 512, "You are not allowed to return a value inside a compute-bound function. You are required to remove the return type of the original function and remove all return statements in it too. Expected 'std::lmk::base::fn' but found '%s'.", function->typeClass->id->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	else {
		ast->dataType = function->dataType;
		ast->typeClass = function->typeClass;
		ast->typeName = function->typeName;
	}

	ast->alias = function->alias;
	ast->rhs = function;

	// Return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parseFunctionDeclaration(LmkParser* this, LmkAst* context) {
	/// The token of current interest.
	LmkToken* token = lmk_parser_peek(this, 0);

	/// Is this function asynchronous?
	boolean objectFound = false;

	// Eat the function keyword we have there.
	lmk_parser_eat(this, TokenFunction, "the 'function' keyword to denote the beginning of this function's declaration");

	/// The abstract syntax tree that represents this function.
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionDeclaration);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->context = context;

	ast->lhs = lmk_ast_init(LmkAstType_Parametric);
	ast->lhs->line = token->line;
	ast->lhs->column = token->column;
	ast->lhs->mutable = false;
	ast->lhs->id = str_clone("$functionParams");
	ast->lhs->context = ast;
	ast->lhs->children = lmk_vec_init(TypePointer);
	ast->lhs->children->mutable = true;

	// After eating the type of function... what comes next logically is the identifier of the function.
	token = lmk_parser_eat(this, TokenIdentifier, "a valid Landmark identifier which represents the name of this function");

	// If we made it this far...
	LmkString* typeName = null;
	LmkString* dataType = null;
	LmkAst* typeClass = null;

	// This is fine.
	ast->raw = lmk_str_cloneString(token->value);

	// The fullname of the function that we use to keep track of overrides
	LmkString* uniqueID = lmk_str_init_sized(token->value->raw, true, token->value->length);

	// Look forward  to sync this correctly
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	// If this is a template definition
	if(token->type == TokenLesser) {
		LmkAst* template = lmk_parser_parseTemplateDeclaration(this, context);
		ast->template = template;

		// This is fair.
		lmk_str_pushString(uniqueID, template->raw);

		// Move the token forward to continue the normal parsing of this function type
		token = lmk_parser_peek(this, 0);

		// We do ths too.
		ast->unsatisfiedTemplates = ast->template->children->length;
	}

	// Now push this.
	lmk_str_push_char(uniqueID, '('); // Push the opening parenthesis

	// Next, move forward by one token, again.
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the argument list of this function.");
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.
	int index = 0;
	// While this is not the end of the arguments list.
	while(token->type != TokenRParen) {
		// If we have found an instance reference...
		if(index == 0 && (token->type == TokenMutable || token->type == TokenThis)) {
			if(!(context->type == LmkAstType_BaseDefinition || context->type == LmkAstType_ClassDefinition)) {
				__lmkPrintError(this->file, "Found a class method that is not inside of a class or a base. This means that we found syntax that looks like 'this' or 'mut this' outside of a class method.", token->line, token->column, true);
			}

			// Declare the AST for this parameter.
			LmkAst* param = lmk_ast_init(LmkAstType_VariableDeclaration);
			param->line = token->line;
			param->column = token->column;
			param->context = ast;
			param->mutable = false;
			param->symbolType = LmkSymbolType_Parameter;
			param->dataType = context->alias;
			param->typeName = str_clone(lmk_getTypeName(this, context->id));
			param->typeClass = context;
			param->scope = LmkAstScope_Local; // This is local to the function.
			objectFound = true;

			// If this all just happens to be fine...
			if(token->type == TokenMutable) {
				// Eat the mutable token
				lmk_parser_eat(this, TokenMutable, "???");

				// Make the parameter mutable.
				param->flags |= LmkAstFlag_Mutable;

				// Advance token to the next string.
				token = lmk_parser_peek(this, 0);
			}

			// This parameter's id is 'this'.
			param->id = str_clone("this");
			lmk_setAliasFromContext(this, ast, param);

			// Eat the this keyword
			lmk_parser_eat(this, TokenThis, "the 'this' keyword to refer to the contextual instance of the class or base it resides in");
			token = lmk_parser_peek(this,  0); // GO to the top now.

			param->typeClass = context;
			lmk_vec_push(ast->lhs->children, param); // Push this up to it.

			// If we find a comma...
			if(token->type == TokenComma) {
				// Eat the comma
				lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.\n");
			}

			// Increase this by 1
			index++;
			continue;
		}

		// Declare the AST for this parameter.
		LmkAst* param = lmk_ast_init(LmkAstType_VariableDeclaration);
		param->line = token->line;
		param->column = token->column;
		param->context = ast;
		param->mutable = false;
		param->symbolType = LmkSymbolType_Parameter;
		param->scope = LmkAstScope_Local; // This is local to the function.

		// Next, parse the identifier...
		token = lmk_parser_eat(this, TokenIdentifier, "a valid identifier that denotes the name of a function parameter");
		param->id = token->value;

		// After that, eat a colon.
		lmk_parser_eat(this, TokenColon, "a colon that would have been before the type of this parameter");

		// Now, it is time to enter the round of types.
		token = lmk_parser_peek(this, 0);

		// if this token is the mut keyword.
		if(token->type == TokenMutable) {
			// Push the mutable keyword and one space to the identifier.
			lmk_str_push(uniqueID, "mut ");

			// Eat the mutable token
			lmk_parser_eat(this, TokenMutable, "???");

			// Make the parameter mutable.
			param->flags |= LmkAstFlag_Mutable;

			// Advance token to the next string.
			token = lmk_parser_peek(this, 0);
		}

		// If the next token is a primitive type.
		LmkAst* typeData = lmk_parser_parseTypeForDeclaration(this, context);
		param->dataType = typeData->dataType;
		param->typeName = typeData->typeName;
		param->typeClass = typeData->typeClass;

		// Append the right type to the uniqueID.
		lmk_str_pushString(uniqueID, typeData->dataType);

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// If we find a comma...
		if(token->type == TokenComma) {
			// Push the comma too.
			lmk_str_push(uniqueID, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.\n");
		}

		// When we are done with anything we need to be doing... just do this.
		token = lmk_parser_peek(this, 0);
		lmk_vec_push(ast->lhs->children, param); // Push this up to it.
		index++; // Increase this by 1.
	}

	// If this is beyond the allowed number of parameters in a single function.
	if(ast->lhs->children->length > 20) {
		__lmkPrintError(this->file, "A single function is only allowed to have up to 20 parameters.", token->line, token->column, true);
	}

	// Now, we expect to
	lmk_parser_eat(this, TokenRParen, "a right parenthesis ')' to close up the list of parameters in the function");

	// The identifier is the value of the token in question.
	lmk_str_push_char(uniqueID, ')'); // Push the closing parenthesis
	ast->id = uniqueID;
	lmk_setAliasFromContext(this, context, ast); // Set the identifier of the Alias of this function.

	if(lmk_isDeclaredInScope(context, ast->id)) {
		lmk_terminateAlreadyDeclaredInScope(this, ast);
	}

	// If this is undefined...
	if(is_undefined(ast->template)) {
		lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});
	}

	// We set the alias for each parameter.
	LmkAst* param = lmk_vec_next(ast->lhs->children);

	// While this is not undefined...
	while(is_not_undefined(param)) {
		// Set the alias of this parameter.
		lmk_setAliasFromContext(this, ast, param);

		// Move this forward.
		param = lmk_vec_next(ast->lhs->children);
	}

	// Reset the iterator so it starts from the top next time.
	ast->lhs->children->cursor = 0;

	// Look forward to the next token.
	token = lmk_parser_peek(this, 0);

	// Now, just in case this function declaration has a type annotation...
	if(token->type == TokenColon) {
		// Eat the colon first.
		lmk_parser_eat(this, TokenColon, "????");

		// This is fair enough because even functions can return functions.
		LmkAst* type = lmk_parser_parseTypeForDeclaration(this, ast);
		typeName = type->typeName;
		dataType = type->dataType;
		typeClass = type->typeClass;
	}

	else {
		typeName = str_clone("?");
		dataType = typeName;
		typeClass = null;
	}

	// If we didn't find any reference to the 'this' object and we are inside a class or base...
	if(!objectFound && (context->type == LmkAstType_ClassDefinition || context->type == LmkAstType_BaseDefinition)) {
		ast->flags |= LmkAstFlag_Static; // Then... this abstract syntax tree is static.
	}

	// Assign the data type and things like that.
	ast->dataType = dataType;
	ast->typeName = typeName;
	ast->typeClass = typeClass;

	// Move the token forward once more.
	token = lmk_parser_peek(this, 0);

	// After the colon... we need to parse the function body.
	if(token->type == TokenLBrace) { // If this is an opening brace...
		// Initialize the children of this function because it now has relevance
		ast->children = lmk_vec_init(TypePointer);
		ast->children->mutable = true;

		// Eat the closing brace.
		lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this function");

		// After eating the left brace... shift the token to the next one.
		token = lmk_parser_peek(this,  0);

		// While this is not a closing brace...
		while(token->type != TokenRBrace) {
			// Parse the statement in the function and then add it to the body of the function as a child.
			lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));

			// There might be a need for this so move the token forward by 1 context.
			token = lmk_parser_peek(this,  0);
		}

		// Eat the closing brace after we are done.
		lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this function");

		// There might be a need for this so move the token forward by 1 context.
		token = lmk_parser_peek(this,  0);
	}

	else if(token->type == TokenSemicolon) {
		lmk_parser_eat(this, TokenSemicolon, "????");
	}

	else {
		// Initialize the children of this function because it now has relevance
		ast->children = lmk_vec_init(TypePointer);
		ast->children->mutable = true;

		// Parse the statement in the function and then add it to the body of the function as a child.
		lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));
	}

	// If this is still undefined...
	if(is_undefined(ast->typeClass)) {
		ast->typeName = str_clone(lmk_getTypeName(this, str_clone("fn")));
		ast->dataType = ast->typeName;
		ast->typeClass = lmk_getClassDeclaration(this, context, str_clone("fn"));
	}

	// This is fair enough
	return ast;
}

LmkAst* lmk_parseStatementInFunction(LmkParser* this, LmkAst* function) {
	// Get the token at the top.
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this is an if expression
	if(token->type == TokenIf) {
		lmk_parser_eat(this, TokenIf, "???"); // Eat the if token first.

		LmkAst* ast = lmk_ast_init(LmkAstType_If);
		ast->line = token->line;
		ast->column = token->column;
		ast->id = str_clone("$if");
		ast->mutable = false;
		ast->context = function;

		// Look ahead
		token = lmk_parser_peek(this, 0);

		// If this is an unnecessary parenthesis
		if(token->type == TokenLParen) {
			if(__compiler->warningLevel > LMK_LEVEL_WARNING_NONE) {
				__lmkPrintWarning(this->file, "Unnecessary parenthesis around the conditional expression for a control structure (if, when, or while)", token->line, token->column);
			}
		}

		// Next we expect an expresion that is a condition.
		LmkAst* condition = lmk_parser_parseExpression(this, function);

		// If this is not boolean, rant.
		if(!lmk_ast_isLogicalOperation(condition)) {
			__lmkPrintError(this->file, "Expected a boolean expression because the validating expression of any if control structure must be a boolean", condition->line, condition->column, true);
		}

		// The left hand side of the abstract syntax tree is the condition variable.
		ast->lhs = condition;

		// This is fair enough so it goes the way we wanted
		token = lmk_parser_peek(this, 0); // Look at the top right now.

		// If this is an opening brace...
		if(token->type == TokenLBrace) { // If this is an opening brace...
			// Initialize the children of this AST because it now matters.
			ast->children = lmk_vec_init(TypePointer);
			ast->children->mutable = true;

			// Eat the opening brace...
			lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this if block");

			// After eating the left brace... shift the token to the next one.
			token = lmk_parser_peek(this,  0);

			// While this is not a closing brace...
			while(token->type != TokenRBrace) {
				// Parse the statement in the function and then add it to the body of the function as a child.
				lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			// Eat the closing brace after we are done.
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this if block");
		}

		else if(token->type == TokenSemicolon) {
			lmk_parser_parseEndOfStatement(this);
		}

		else {
			// Initialize the children of the AST because it also matters right now.			
			ast->children = lmk_vec_init(TypePointer);
			ast->children->mutable = true;

			// Parse the statement in the function and then add it to the body of the function as a child.
			lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));
		}

		// Move forward by one context here.
		token = lmk_parser_peek(this, 0);

		// If this is an else block...
		if(token->type == TokenElse) {
			LmkAst* otherwise = lmk_ast_init(LmkAstType_Else);
			otherwise->line = token->line;
			otherwise->column = token->column;
			otherwise->mutable = false;
			otherwise->id = str_clone("$else");
			otherwise->context = function;
			otherwise->children = lmk_vec_init(TypePointer);
			otherwise->children->mutable = true;

			// Eat this token
			lmk_parser_eat(this, TokenElse, "????ELSE????");
			token = lmk_parser_peek(this, 0); // Look ahead by one token.

			// This is fair enough.
			if(token->type == TokenLBrace) { // If this is an opening brace...
				lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of an else block");

				// After eating the left brace... shift the token to the next one.
				token = lmk_parser_peek(this,  0);

				// While this is not a closing brace...
				while(token->type != TokenRBrace) {
					// Parse the statement in the function and then add it to the body of the function as a child.
					lmk_ast_addChild(otherwise, lmk_parseStatementInFunction(this, otherwise));

					// There might be a need for this so move the token forward by 1 context.
					token = lmk_parser_peek(this,  0);
				}

				// Eat the closing brace after we are done.
				lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of an else block");
			}

			else if(token->type == TokenSemicolon) {
				lmk_parser_parseEndOfStatement(this);
			}

			else {
				// Parse the statement in the function and then add it to the body of the function as a child.
				lmk_ast_addChild(otherwise, lmk_parseStatementInFunction(this, otherwise));
			}

			// The right hand side of the if expression is the else expression.
			ast->rhs = otherwise;
		}

		// Return the abstract syntax tree we have built.
		return ast;
	}

	else if(token->type == TokenLet) {
		// Parse the statement...
		LmkAst* ast = lmk_parseVariableDeclaration(this, function);

		// This is a local variable
		ast->scope |= LmkAstScope_Local;

		// Return the abstract syntax tree.
		return ast;
	}

	else if(token->type == TokenWhen) {
		lmk_parser_eat(this, TokenWhen, "???"); // Eat the if token first.

		LmkAst* ast = lmk_ast_init(LmkAstType_When);
		ast->line = token->line;
		ast->column = token->column;
		ast->id = str_clone("$when");
		ast->mutable = false;
		ast->context = function;
		ast->children = lmk_vec_init(TypePointer);
		ast->children->mutable = true;

		// Look ahead
		token = lmk_parser_peek(this, 0);

		// If this is an unnecessary parenthesis
		if(token->type == TokenLParen) {
			if(__compiler->warningLevel > LMK_LEVEL_WARNING_NONE) {
				__lmkPrintWarning(this->file, "Unnecessary parenthesis around the conditional expression for a control structure (if, when, or while)", token->line, token->column);
			}
		}

		// Next we expect an expresion that is a condition.
		LmkAst* condition = lmk_parser_parseExpression(this, function);

		// If this is not boolean, rant.
		if(!lmk_ast_isLogicalOperation(condition)) {
			printf("Condition Type: '%s'\n", lmk_str_toCString(condition->dataType));
			__lmkPrintError(this->file, "Expected a boolean expression because the validating expression of any when control structure must be a boolean", condition->line, condition->column, true);
		}

		// The left hand side of the abstract syntax tree is the condition variable.
		ast->lhs = condition;

		// This is fair enough so it goes the way we wanted
		token = lmk_parser_peek(this, 0); // Look at the top right now.

		// If this is an opening brace...
		if(token->type == TokenLBrace) { // If this is an opening brace...
			lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this when block");

			// After eating the left brace... shift the token to the next one.
			token = lmk_parser_peek(this,  0);

			// While this is not a closing brace...
			while(token->type != TokenRBrace) {
				// Parse the statement in the function and then add it to the body of the function as a child.
				lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			// Eat the closing brace after we are done.
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this when block");
		}

		else if(token->type == TokenSemicolon) {
			lmk_parser_parseEndOfStatement(this);
		}

		else {
			// Parse the statement in the function and then add it to the body of the function as a child.
			lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));
		}

		// Return this abstract syntax tree.
		return ast;
	}

	else if(token->type == TokenWhile) {
		lmk_parser_eat(this, TokenWhile, "???"); // Eat the if token first.

		LmkAst* ast = lmk_ast_init(LmkAstType_While);
		ast->line = token->line;
		ast->column = token->column;
		ast->id = str_clone("$while");
		ast->mutable = false;
		ast->context = function;
		ast->children = lmk_vec_init(TypePointer);
		ast->children->mutable = true;

		// Look ahead
		token = lmk_parser_peek(this, 0);

		// If this is an unnecessary parenthesis
		if(token->type == TokenLParen) {
			if(__compiler->warningLevel > LMK_LEVEL_WARNING_NONE) {
				__lmkPrintWarning(this->file, "Unnecessary parenthesis around the conditional expression for a control structure (if, when, or while)", token->line, token->column);
			}
		}

		// Next we expect an expresion that is a condition.
		LmkAst* condition = lmk_parser_parseExpression(this, function);

		// If this is not boolean, rant.
		if(!lmk_ast_isLogicalOperation(condition)) {
			__lmkPrintError(this->file, "Expected a boolean expression because the validating expression of any while loop must be a boolean", condition->line, condition->column, true);
		}

		// The left hand side of the abstract syntax tree is the condition variable.
		ast->lhs = condition;

		// This is fair enough so it goes the way we wanted
		token = lmk_parser_peek(this, 0); // Look at the top right now.

		// If this is an opening brace...
		if(token->type == TokenLBrace) { // If this is an opening brace...
			lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this while loop");

			// After eating the left brace... shift the token to the next one.
			token = lmk_parser_peek(this,  0);

			// While this is not a closing brace...
			while(token->type != TokenRBrace) {
				// Parse the statement in the function and then add it to the body of the function as a child.
				lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			// Eat the closing brace after we are done.
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this while loop");
		}

		else if(token->type == TokenSemicolon) {
			lmk_parser_parseEndOfStatement(this);
		}

		else {
			// Parse the statement in the function and then add it to the body of the function as a child.
			lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));
		}

		// Return this abstract syntax tree.
		return ast;
	}

	else if(token->type == TokenForever) {
		lmk_parser_eat(this, TokenForever, "???"); // Eat the if token first.

		LmkAst* ast = lmk_ast_init(LmkAstType_Forever);
		ast->line = token->line;
		ast->column = token->column;
		ast->id = str_clone("$forever");
		ast->mutable = false;
		ast->context = function;
		ast->children = lmk_vec_init(TypePointer);
		ast->children->mutable = true;

		// This is fair enough so it goes the way we wanted
		token = lmk_parser_peek(this, 0); // Look at the top right now.

		// If this is an opening brace...
		if(token->type == TokenLBrace) { // If this is an opening brace...
			lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this forever loop");

			// After eating the left brace... shift the token to the next one.
			token = lmk_parser_peek(this,  0);

			// While this is not a closing brace...
			while(token->type != TokenRBrace) {
				// Parse the statement in the function and then add it to the body of the function as a child.
				lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			// Eat the closing brace after we are done.
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this forever loop");
		}

		else if(token->type == TokenSemicolon) {
			lmk_parser_parseEndOfStatement(this);
		}

		else {
			// Parse the statement in the function and then add it to the body of the function as a child.
			lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));
		}

		// Return this abstract syntax tree.
		return ast;
	}

	// Now... a label.
	else if(token->type == TokenLabel) {
		lmk_parser_eat(this, TokenLabel, "??? LABEL ???");

		// What we use as the value of the label.
		LmkString* label = lmk_str_init("$$$", true);

		// Eat the token or... something like that.
		token = lmk_parser_eat(this, TokenIdentifier, "an identifier for this label. The identifier is allowed to comprise of underscores, alphabets, and numbers. However, it must either start with an underscore or an alphabetic character.");
		lmk_parser_eat(this, TokenColon, "a colon ':' after the identifier of the label to indicate what exactly the label is marking.");

		// Push the identifier to the label.
		lmk_str_pushString(label, token->value);

		// Next, we parse this statement,
		LmkAst *next = lmk_parseStatementInFunction(this, function);

		// This is nice. 
		if(next->type != LmkAstType_While && next->type != LmkAstType_Forever) {
			__lmkPrintError(this->file, "Labels are only (currently) allowed to name a while or forever loop.", next->line, next->column, true);
		}

		// This is fair.
		next->id = label; // Set the identifier of the symbol.
		lmk_setAliasFromContext(this, function, next); // Set the alias of the symbol too.

		// Return this abstract syntax tree.
		return next;
	}

	else if(token->type == TokenReturn) {
		// First, eat the return statement.
		lmk_parser_eat(this, TokenReturn, "return instruction while parsing function body.");

		// The return expression
		LmkAst* rValue =  lmk_parser_parseExpression(this, function);
		LmkAst* ast = lmk_parser_makeReturnStatement(this, function, rValue);

		// if this has not been defined yet.
		if(is_undefined(function->typeClass)) {
			function->typeClass = rValue->typeClass;
			function->dataType = rValue->dataType;
			function->typeName = rValue->typeName;
		}

		else if(!lmk_str_equals(rValue->dataType, function->typeClass->dataType)) {
			char buffer[512];
			snprintf(
				buffer, 512, 
				"The function '%s' cannot return a '%s' because the return type has already been bound as '%s'",
				is_undefined(function->alias) ? "<???>" : function->alias->raw, 
				is_undefined(rValue->dataType) ? "<???>" : rValue->dataType->raw,
				is_undefined(function->typeClass->dataType) ? "<???>" : function->typeClass->dataType->raw);
			__lmkPrintError(this->file, buffer, rValue->line, rValue->column, true);
		}
		
		// The end of the statement.
		lmk_parser_parseEndOfStatement(this);

		// Return the return expression.
		return ast;
	}

	else if(token->type == TokenLock) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenLock, "lock statement while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* id = lmk_parser_parseStatement(this, function, true);

		// After that, we put the lock statement in there.
		LmkAst* lockStmt = lmk_parser_makeDirectiveStatement(this, function, LmkAstDirective_Lock, null, id);
		lockStmt->id = str_clone("$lockStatement");
		lockStmt->typeClass = function; // We use this to keep track of who locked this statement.

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);

		// Return the lock expression.
		return lockStmt;
	}
	
	else if(token->type == TokenUnlock) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenUnlock, "unlock statement while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* id = lmk_parser_parseStatement(this, function, true);

		// After that, we put the lock statement in there.
		LmkAst* lockStmt = lmk_parser_makeDirectiveStatement(this, function, LmkAstDirective_Unlock, null, id);
		lockStmt->id = str_clone("$unlockStatement");
		lockStmt->typeClass = function; // We use this to keep track of who locked this statement.

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);

		// Return the lock expression.
		return lockStmt;
	}

	else if(token->type == TokenJump) {
		// First, eat the lock instruction.
		__lmkPrintError(this->file, "The 'jump' keyword is currently disabled and is reserved. This instruction might become available in the future if we identify a need for it.", token->line, token->column, true);

		// Something like this.
		lmk_parser_eat(this, TokenJump, "jump statement while parsing function body.");
		lmk_parser_eat(this, TokenLabel, "a label '$' indicating the label belonging to the position you want to escape to.");

		// Look ahead to see what comes next.
		token = lmk_parser_peek(this, 0);

		// Next, err... parse the identifier we are supposed to lock.
		LmkString* label = lmk_str_init("$$$", true);
		lmk_str_pushString(label, token->value);

		// We go away.
		LmkAst* id = lmk_parser_parseStatement(this, function, true);

		// After that, we put the lock statement in there.
		LmkAst* stmt = lmk_parser_makeDirectiveStatement(this, function, LmkAstDirective_Jump, null, id);
		stmt->id = str_clone("$jumpStatement");
		stmt->typeClass = function; // We use this to keep track of who locked this statement.

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);

		// Return the lock expression.
		return stmt;
	}

	else if(token->type == TokenBreak) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenBreak, "break statement while parsing function body.");

		// Look ahead to see what comes next.
		token = lmk_parser_peek(this, 0);

		// If this is fine...
		LmkString* label = lmk_str_init(null, true);
		
		// If this is the label token...
		if(token->type == TokenLabel) {
			// First, eat the label token.
			lmk_parser_eat(this, TokenLabel, "label '$' token while parsing a break instruction.");
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name attached to this label");

			// Next push all relevant info to the top of this string.
			lmk_str_push(label, "$$$");
			lmk_str_pushString(label, token->value);
		}

		else {
			lmk_str_push(label, "**");
		}

		/*
		TODO: This validity check happens during emission.
		// This is fair enough.
		LmkAst* id = lmk_findLoopById(function, label);

		// If this is null.
		if(is_undefined(id)) {
			__lmkPrintError(this->file, "There is no loop around this break statement that matches the label if specified OR in the body of the function if no label was specified at all.", token->line, token->column,  true);
		}
		*/

		// After that, we put the lock statement in there.
		LmkAst* stmt = lmk_parser_makeDirectiveStatement(this, function, LmkAstDirective_Break, null, null);
		stmt->id = str_clone("$breakStatement");
		stmt->alias = label; // Set this so we remember it.

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);

		// Return the lock expression.
		return stmt;
	}

	else if(token->type == TokenContinue) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenContinue, "continue statement while parsing function body.");

		// Look ahead to see what comes next.
		token = lmk_parser_peek(this, 0);

		// If this is fine...
		LmkString* label = lmk_str_init(null, true);
		
		// If this is the label token...
		if(token->type == TokenLabel) {
			// First, eat the label token.
			lmk_parser_eat(this, TokenLabel, "label '$' token while parsing a continue instruction.");
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name attached to the label for the look that you wish to continue.");

			// Next push all relevant info to the top of this string.
			lmk_str_push(label, "$$$");
			lmk_str_pushString(label, token->value);
		}

		else {
			lmk_str_push(label, "**");
		}

		// After that, we put the lock statement in there.
		LmkAst* stmt = lmk_parser_makeDirectiveStatement(this, function, LmkAstDirective_Continue, null, null);
		stmt->id = str_clone("$continueStatement");
		stmt->alias = label; // Set this so we remember it.

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);

		// Return the lock expression.
		return stmt;
	}

	else if(token->type == TokenTest) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenTest, "test expression while parsing function body.");

		// Next, err... parse the expression we are supposed to test.
		LmkAst* id = lmk_parser_parseStatement(this, function, true);

		// After that, we put the test statement in there.
		LmkAst* stmt = lmk_parser_makeDirectiveStatement(this, function, LmkAstDirective_Test, null, id);
		stmt->id = str_clone("$testExpression");
		stmt->typeClass = function; // We just do this because it might come in handy.

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);

		// Return the lock expression.
		return stmt;
	}

	else if(token->type == TokenDefer) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenDefer, "defer expression while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* expression = lmk_parser_parseStatement(this, function, true);

		// If this is not a function call...
		if(expression->resolvedType != LmkAstType_FunctionCall) {
			__lmkPrintError(this->file, "The 'defer' expression can only be used on a function call. Attempting to defer something else would result in undefined behaviour so the compiler just blocks all attempts to do this.", token->line, token->column, true);
		}

		// After that, we put the lock statement in there.
		LmkAst* stmt = lmk_parser_makeDirectiveStatement(this, function, LmkAstDirective_Defer, null, expression);
		stmt->id = str_clone("$deferExpression");
		stmt->typeClass = function; // We use this to keep track of who locked this statement.

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);

		// Return the lock expression.
		return stmt;
	}

	else if(token->type == TokenDelete) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenDelete, "delete expression while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* id = lmk_parser_parseStatement(this, function, true);

		// After that, we put the lock statement in there.
		LmkAst* stmt = lmk_parser_makeDirectiveStatement(this, function, LmkAstDirective_Delete, null, id);
		stmt->id = str_clone("$deleteExpression");
		stmt->typeClass = function; // We use this to keep track of who locked this statement.

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);

		// Return the lock expression.
		return stmt;
	}

	else if(token->type == TokenBlock) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenBlock, "block expression while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* fn = lmk_parser_parseStatement(this, function, true);

		// If this is not a function call...
		if(fn->resolvedType != LmkAstType_FunctionCall) {
			__lmkPrintError(this->file, "The 'block' expression can only be used on a function call. The block expression is used to tell the runtime that it should BLOCK until the function call it is modifying has been completed. It is worth noting that this would ONLY block the thread of execution that the function that invoked the blocking function comes from to minimize the effect of a blocking function.", token->line, token->column, true);
		}

		// After that, we put the lock statement in there.
		LmkAst* stmt = lmk_parser_makeDirectiveStatement(this, function, LmkAstDirective_Block, null, fn);
		stmt->id = str_clone("$blockExpression");
		stmt->typeClass = function; // We use this to keep track of who locked this statement.

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);

		// Return the lock expression.
		return stmt;
	}
	
	else if(token->type == TokenUpdate) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenUpdate, "update expression while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* expression = lmk_parser_parseStatement(this, function, true);

		// If this is not a function call...
		if(expression->resolvedType != LmkAstType_Identifier) {
			__lmkPrintError(this->file, "The 'update' expression can only be used on an identifier. Attempting to update something else that is not an identifier might lead to undefined behavior so the compiler helps you avoid that hoop. The update expression is used to change the object that is referenced by an alias into the right hand side of the argument.", token->line, token->column, true);
		}

		// Next... eat the to expression.
		lmk_parser_eat(this, TokenTo, "a `to` token after the identifier you wish to use as an alias AND before the expression you wish it to alias.");

		// This is fair enough.
		LmkAst* rhs = lmk_parser_parseStatement(this, function, true);

		// After that, we put the lock statement in there.
		LmkAst* stmt = lmk_parser_makeDirectiveStatement(this, function, LmkAstDirective_Update, expression, rhs);
		stmt->id = str_clone("$updateExpression");
		stmt->typeClass = function; // We use this to keep track of who locked this statement.

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);

		// Return the lock expression.
		return stmt;
	}

	else if(token->type == TokenTake) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenTake, "take expression while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* expression = lmk_parser_parseStatement(this, function, true);

		// After that, we put the lock statement in there.
		LmkAst* stmt = lmk_parser_makeDirectiveStatement(this, function, LmkAstDirective_Take, null, expression);
		stmt->id = str_clone("$takeExpression");
		stmt->typeClass = function; // We use this to keep track of who locked this statement.

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);

		// Return the lock expression.
		return stmt;
	}

	else {
		// Parse the statement...
		LmkAst* ast = lmk_parser_parseStatement(this, function, false);

		// Parse the end of the statement.
		lmk_parser_parseEndOfStatement(this);

		// Return the abstract syntax tree.
		return ast;
	}
}

LmkAst* lmk_parseFunctionAsType(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);

	// Eat the function token.
	lmk_parser_eat(this, TokenFunction, "?????");
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the type information for this function type");

	// Move the token forward and look at what comes next.
	token = lmk_parser_peek(this, 0);
	LmkString* typeID = lmk_str_init("fn", true);
	lmk_str_push_char(typeID, '(');

	// THe abstract syntax we would be returning.
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionalType);
	ast->line = token->line;
	ast->column = token->column;
	ast->id = str_clone("fn");
	ast->typeClass = lmk_getClassDeclaration(this, context, token->value);
	ast->children = lmk_vec_init(TypePointer);
	ast->children->mutable = true;
	ast->children->disposableItems = true;

	// While this is something like this.
	while(token->type != TokenRParen) {
		uint32_t flags = 0;

		// if this token is the mut keyword.
		if(token->type == TokenMutable) {
			// Eat the mutable token
			lmk_parser_eat(this, TokenMutable, "???");

			// Make the parameter mutable.
			flags |= LmkAstFlag_Mutable;

			// Advance token to the next string.
			token = lmk_parser_peek(this, 0);
		}

		// If this even happens...
		LmkAst* typeParam;

		// Parse this as a type for a declaration.
		if(flags & LmkAstFlag_Mutable) {
			// Push the mutable keyword and one space to the identifier.
			lmk_str_push(typeID, "mut ");
		}

		typeParam = lmk_parser_parseTypeForDeclaration(this, context);
		typeParam->flags = flags;

		// Now, we get the data type of this lad and push it to the uniqueID
		lmk_str_pushString(typeID, typeParam->dataType);

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// If we find a comma...
		if(token->type == TokenComma) {
			// Push the comma too.
			lmk_str_push(typeID, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.\n");

			// Move forward and push this to the list of parameters.
			token = lmk_parser_peek(this, 0);
		}

		// This is what we to the top.
		lmk_vec_push(ast->children, typeParam);
	}

	lmk_parser_eat(this, TokenRParen, "a closing parenthesis ')' to close the body of this functional type.");
	lmk_str_push_char(typeID, ')');

	// Change this up a little bit.
	ast->typeName = typeID;
	ast->dataType = typeID;
	ast->raw = typeID;

	return ast;
}

LmkAst* lmk_createFunctionalType(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionalType);
	ast->line = token->line;
	ast->column = token->column;
	ast->id = str_clone("fn");
	ast->typeClass = ast;
	ast->children = lmk_vec_init(TypePointer);
	ast->children->mutable = true;
	ast->children->disposableItems = true;
	return ast;
}

LmkAst* lmk_parseFunctionAsValue(LmkParser* this, LmkAst* context) {
	/// The token of current interest is the function keyword.
	LmkToken* token = lmk_parser_eat(this, TokenFunction, "the 'function' keyword to denote the beginning of this function's declaration");

	/// The abstract syntax tree that represents this function.
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionDeclaration);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->context = context; // These are typically anonymous.

	ast->lhs = lmk_ast_init(LmkAstType_Parametric);
	ast->lhs->line = token->line;
	ast->lhs->column = token->column;
	ast->lhs->mutable = false;
	ast->lhs->id = str_clone("$functionParams");
	ast->lhs->context = ast;
	ast->lhs->children = lmk_vec_init(TypePointer);
	ast->lhs->children->mutable = true;

	// If we made it this far...
	char tempest[32];
	memset(tempest, 0, 32);
	sprintf(tempest, "%p", ast); // Something like this.
	LmkAst* typeClass = lmk_createFunctionalType(this, context);

	// The fullname of the function that we use to keep track of overrides
	ast->raw = lmk_str_init(null, true);

	// Something like this.
	LmkString* uniqueID = lmk_str_init("fn(", true); // To further diversify the identifier.

	// Look forward  to sync this correctly
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	// Next, move forward by one token, again.
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the argument list of this function.");
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	// While this is not the end of the arguments list.
	while(token->type != TokenRParen) {
		// This is fair enough.
		LmkAst* locate = lmk_parser_getSymbolById(this, context, token->value);

		// Declare the AST for this parameter.
		LmkAst* param = lmk_ast_init(LmkAstType_VariableDeclaration);
		param->line = token->line;
		param->column = token->column;
		param->context = ast;
		param->mutable = false;
		param->scope = LmkAstScope_Local; // This is local to the function.

		// Next, parse the identifier...
		token = lmk_parser_eat(this, TokenIdentifier, "a valid identifier that denotes the name of a function parameter");
		param->id = token->value;

		// If this is found and it is not some kind of override....
		if(is_not_undefined(locate) && locate->type == LmkAstType_VariableDeclaration && lmk_parser_peek(this, 0)->type != TokenColon) {
			// Append the right type to the uniqueID.
			lmk_str_pushString(uniqueID, locate->dataType);

			// Push this up to it as is....
			lmk_vec_push(ast->lhs->children, locate);

			// Look ahead.
			token = lmk_parser_peek(this, 0);
		}

		else  {
			// After that, eat a colon.
			lmk_parser_eat(this, TokenColon, "a colon that would have been before the type of this parameter");

			// Now, it is time to enter the round of types.
			token = lmk_parser_peek(this, 0);

			// if this token is the mut keyword.
			if(token->type == TokenMutable) {
				// Push the mutable keyword and one space to the identifier.
				lmk_str_push(uniqueID, "mut ");

				// Eat the mutable token
				lmk_parser_eat(this, TokenMutable, "???");

				// Make the parameter mutable.
				param->flags |= LmkAstFlag_Mutable;

				// Advance token to the next string.
				token = lmk_parser_peek(this, 0);
			}

			// If the next token is a primitive type.
			LmkAst* typeData = lmk_parser_parseTypeForDeclaration(this, context);
			param->dataType = typeData->dataType;
			param->typeName = typeData->typeName;
			param->typeClass = typeData->typeClass;

			// Append the right type to the uniqueID.
			lmk_str_pushString(uniqueID, typeData->dataType);

			// Move the token forward once more.
			token = lmk_parser_peek(this, 0);

			// Now you can push this up to it.
			lmk_vec_push(ast->lhs->children, param); // Push this up to it.
		}

		// If we find a comma...
		if(token->type == TokenComma) {
			// Push the comma too.
			lmk_str_push(uniqueID, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.\n");
		}

		// When we are done with anything we need to be doing... just do this.
		token = lmk_parser_peek(this, 0);
	}

	// Now, we expect to
	lmk_parser_eat(this, TokenRParen, "a right parenthesis ')' to close up the list of parameters in the function");

	// The identifier is the value of the token in question.
	lmk_str_push_char(uniqueID, ')'); // Push the closing parenthesis

	// If this is beyond the allowed number of parameters in a single function.
	if(ast->lhs->children->length > 20) {
		__lmkPrintError(this->file, "A single function is only allowed to have up to 20 parameters.", token->line, token->column, true);
	}

	// We set the alias for each parameter.
	LmkAst* param = lmk_vec_next(ast->lhs->children);

	// While this is not undefined...
	while(is_not_undefined(param)) {
		// Set the alias of this parameter.
		lmk_setAliasFromContext(this, ast, param);

		// Move this forward.
		param = lmk_vec_next(ast->lhs->children);
	}

	// Reset the iterator so it starts from the top next time.
	ast->lhs->children->cursor = 0;

	// Assign the data type and things like that.
	typeClass->dataType = uniqueID;
	ast->raw = uniqueID;
	ast->dataType = typeClass->dataType; // To further diversify the identifier.
	ast->typeName = ast->dataType;
	ast->typeClass = typeClass;

	// Now we set the identifier of this anonymous function
	ast->id = lmk_str_init("<", true); // Randomize the identifier of this anonymous function as much as possible
	lmk_str_push(ast->id, tempest);
	lmk_str_push(ast->id, ">::");
	lmk_str_pushString(ast->id, uniqueID);
	lmk_setAliasFromContext(this, context, ast); // Set the identifier of the alias of this function.

	// Move the token forward once more.
	token = lmk_parser_peek(this, 0);

	// After the colon... we need to parse the function body.
	if(token->type == TokenLBrace) { // If this is an opening brace...
		// Initialize the children of this function because it now has relevance
		ast->children = lmk_vec_init(TypePointer);
		ast->children->mutable = true;

		// Eat the closing brace.
		lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this function");

		// After eating the left brace... shift the token to the next one.
		token = lmk_parser_peek(this,  0);

		// While this is not a closing brace...
		while(token->type != TokenRBrace) {
			// Parse the statement in the function and then add it to the body of the function as a child.
			lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));

			// There might be a need for this so move the token forward by 1 context.
			token = lmk_parser_peek(this,  0);
		}

		// Eat the closing brace after we are done.
		lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this function");

		// There might be a need for this so move the token forward by 1 context.
		token = lmk_parser_peek(this,  0);
	}

	else if(token->type == TokenSemicolon) {
		lmk_parser_eat(this, TokenSemicolon, "????");
	}

	else if(token->type == TokenArrow) {
		// Eat the arrow token
		token = lmk_parser_eat(this, TokenArrow, "??? Could not eat the Arrow Token in Constructor Declaration ???");

		// Create a return expression since it is just syntactic sugar for a return statement.
		LmkAst* result = lmk_parseStatementInFunction(this, context);

		// What we tie into it.
		LmkAst* returnExpr;

		if(is_not_undefined(result) && str_equals(result->typeName, "fn")) {
			returnExpr = result;
		}

		else {
			returnExpr = lmk_parser_makeReturnStatement(this, context, result);
		}

		// If the value you find there somehow is not what we expected...
		if(!lmk_str_equals(returnExpr->rhs->dataType, context->alias)) {
			char buffer[2048];
			sprintf(buffer, "Unexpected type '%s' for the right hand side of a lambda function. Expected '%s'.", lmk_str_toCString(returnExpr->rhs->dataType), lmk_str_toCString(context->alias));
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		lmk_ast_addChild(ast, returnExpr);
	}

	else {
		// Initialize the children of this function because it now has relevance
		ast->children = lmk_vec_init(TypePointer);
		ast->children->mutable = true;

		// Parse the statement in the function and then add it to the body of the function as a child.
		lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));
	}

	// If this is undefined...
	lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});

	// This is fair enough
	return ast;
}

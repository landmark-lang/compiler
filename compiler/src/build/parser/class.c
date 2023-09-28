#include <lmc/parser.h>
#include <lmk/console.h>
#include <lmc/build.h>

LmkAst* lmk_getSymbolByRaw(LmkAst* this, LmkString* raw) {
	LmkAst* child;

	// We first start with the parameters for functions
	if(this->type == LmkAstType_FunctionDeclaration) {
		// Look into the children of the parameters.
		child = lmk_vec_next(this->lhs->children);

		while(is_not_undefined(child)) {
			if(lmk_str_equals(child->raw, raw)) {
				this->lhs->children->cursor = 0;
				return child;
			}

			// So... we probably did not find it.
			child = lmk_vec_next(this->lhs->children);
		}

		// Reset the cursor anyways.
		this->lhs->children->cursor = 0;
	}

	// If this has a template declaration...
	if(is_not_undefined(this->template)) {
		child = lmk_vec_next(this->template->children);

		while(is_not_undefined(child)) {
			if(lmk_str_equals(child->raw, raw)) {
				this->template->children->cursor = 0;
				return child;
			}

			// So... we probably did not find it.
			child = lmk_vec_next(this->template->children);
		}

		// Reset the cursor anyways.
		this->template->children->cursor = 0;
	}

	// If this has children	
	if(is_not_undefined(this->children)) {
		// If this was not a function declaration, or we couldn't find it there...
		child = lmk_vec_next(this->children);

		while(is_not_undefined(child)) {
			if(lmk_str_equals(child->raw, raw)) {
				this->children->cursor = 0;
				return child;
			}

			// So... we probably did not find it.
			child = lmk_vec_next(this->children);
		}

		// Reset the cursor.
		this->children->cursor = 0;
	}

	// Fair enough.
	return null;
}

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

LmkAst* lmk_parseFunctionCallWithHint(LmkParser* this, LmkAst* context, LmkAst* hint, LmkAst* lhs) {
	// This is fair enough.
	LmkToken* token = lmk_parser_peek(this, 0);
	
	// The string where we keep the identifier of the 
	LmkString* uniqueID = lmk_str_init(null, true);

	// Push this to the top of the unique ID.
	lmk_str_pushString(uniqueID, hint->raw);

	// For now we do not care if it is null or not. We just do it.
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionCall);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->context = context;
	ast->raw = lmk_str_cloneString(hint->raw);
	ast->lhs = lmk_ast_init(LmkAstType_Parametric);
	ast->lhs->line = token->line;
	ast->lhs->column = token->column;
	ast->lhs->mutable = false;
	ast->lhs->id = str_clone("$functionArgs");
	ast->lhs->context = ast;
	ast->lhs->children = lmk_vec_init(TypePointer);
	ast->lhs->children->mutable = true;

	// If we have found a less than symbol...
	if(token->type == TokenLesser) {
		LmkAst* template = lmk_parser_parseTemplateUtilization(this, context);
		ast->template = template;
		lmk_str_pushString(uniqueID, template->raw);
	}

	// Now eat the left parenthesis
	lmk_parser_eat(this, TokenLParen, "left parenthesis '(' to start the list of arguments.");

	// Push the opening parenthesis to the... string.
	lmk_str_push_char(uniqueID, '(');

	// Move forward a little bit.
	token = lmk_parser_peek(this, 0);

	if(is_not_undefined(lhs)) {
		if(hint->flags & LmkAstFlag_Static);

		else {
			LmkAst* this = lmk_ast_getChildFrom(hint, str_clone("this"));

			// This is what we to the top.
			lmk_vec_push(ast->lhs->children, this);
		}
	}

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

	// Something like this.
	LmkAst* function = hint->flags & LmkAstFlag_Static ? null : hint;

	// If this is not defined... push forward.
	if(is_undefined(function)) {
		function = lmk_ast_getChildFrom(hint->context, uniqueID);
	}

	// If this is undefined.
	if(is_undefined(function)) {
		// If this was not there... look for it here.
		function = lmk_getSymbolByRaw(hint->context, ast->raw);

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

LmkAst* lmk_parseVariableWithHint(LmkParser* this, LmkToken* token, LmkAst* context, LmkAst* var) {
	LmkAst* ast = lmk_ast_init(LmkAstType_Identifier);
	ast->column = token->column;
	ast->line = token->line;
	ast->context = context;
	ast->alias = var->alias;
	ast->dataType = var->dataType;
	ast->dependencies = var->dependencies;
	ast->directive = var->directive;
	ast->flags = var->flags;
	ast->id = lmk_str_cloneString(var->id);
	ast->mutable = var->mutable;
	ast->op = var->op;
	ast->scope = var->scope;
	ast->symbolType = LmkSymbolType_Identifier;
	ast->typeName = var->typeName;
	ast->attributes = var->attributes;
	ast->typeClass = var->typeClass;
	ast->lhs = var;
	return lmk_parser_parseSubscriptOperator(this, context, ast);
}

LmkAst* lmk_parseTupleAccess(LmkParser* this, LmkAst* context, LmkAst* lhs) {
	// Get the type that represents this tuple.
	LmkAst* tuple = lhs->typeClass;

	// If this comes from a rather strange place which might typically be a class or function....
	if(is_not_undefined(tuple) && tuple->type == LmkAstType_TypeIdentifier) {
		tuple = tuple->typeClass;
	}

	if(is_undefined(tuple) || tuple->type != LmkAstType_TupleType) {
		char buffer[1024];
		sprintf(buffer, "Expected a std::lmk::base::tuple as the left hand side of this argument. We found '%s(%d)'\n", is_not_undefined(tuple) ? lmk_str_toCString(tuple->alias) : "<undefined>", tuple->type);
		__lmkPrintError(this->file, buffer, lhs->line, lhs->column, true);
	}

	// Find Just getting this one.
	LmkToken* token = lmk_parser_eat(this, TokenLiteralInt, "an integer that denotes the index of this tuple item");

	// Parse this literal.
	int index = atoll(lmk_str_toCString(token->value));

	// If this is out of bounds.
	if(index >= tuple->children->length) {
		char buffer[1024];
		sprintf(buffer, "This tuple does not have the required number of elements for this index to be valid. Maximum we expected is '%ld' but we found '%u'. \n", tuple->children->length - 1, index);
		__lmkPrintError(this->file, buffer, lhs->line, lhs->column, true);
	}

	// Retrieve the type
	LmkAst* type = lmk_vec_itemAt(tuple->children, index);

	// This is fine.
	LmkAst* ast = lmk_ast_init(LmkAstType_Identifier);
	ast->column = token->column;
	ast->line = token->line;
	ast->context = context;
	ast->alias = token->value;
	ast->dataType = type->alias;
	ast->id = token->value;
	ast->typeName = type->alias;
	ast->typeClass = type;

	// Eat the label suffix.
	lmk_parser_eat(this, TokenLabel, "the '$' suffix to denote that this is from a tuple");

	return ast;
}

LmkAst* lmk_parseObjectReferenceFromClass(LmkParser* this, LmkAst* context, LmkAst* lhs, LmkAst* originalClass) {
	// First, let's look at what is on top.
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkString* id = str_clone("$fieldReference");

	if(token->type != TokenDotClass) {
		return lhs; // Just return this if the next token is not a dot for the class.
	}

	// First... eat the dot for the class
	lmk_parser_eat(this, TokenDotClass, "??? Dot Class in lmk_parser_parseObjectReference(LmkParser*, LmkAst*, LmkAst*)");
	token = lmk_parser_peek(this, 0);

	// Now... parse the right hand side.
	LmkAst* rhs;
	boolean groupedExpression = false;
	LmkAst* classInQuestion = originalClass, *nextOne;

	// How 
	if(token->type == TokenLParen) {
		groupedExpression = true;
		lmk_parser_eat(this, TokenLParen, "????");
		token = lmk_parser_peek(this, 0);
	}

	// If this is a number...
	if(token->type == TokenLiteralInt || str_equals(lhs->typeClass->id, "tuple")) {
		rhs = lmk_parseTupleAccess(this, context, lhs);
		nextOne = rhs->typeClass;
	}

	else if(str_equals(originalClass->id, "any")) {
		token = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of the member in this class.");
		
		rhs = lmk_ast_init(LmkAstType_Identifier);
		rhs->column = token->column;
		rhs->line = token->line;
		rhs->context = context;

		// This is fair.
		rhs->alias = lmk_str_init_sized(lhs->alias->raw, true, lhs->alias->length);
		lmk_str_push_char(rhs->alias, '.');
		lmk_str_pushString(rhs->alias, token->value);

		// This is fair enough
		rhs->typeClass = originalClass;
		rhs->dataType = rhs->typeClass->alias;
		rhs->typeName = rhs->dataType;
		rhs->flags = lhs->flags;
		rhs->lhs = lhs;
		rhs->id = token->value;
		rhs->scope = lhs->scope;
		rhs->mutable = false;
		rhs->symbolType = LmkSymbolType_Identifier;

		// Something like this.
		nextOne = originalClass;
	}

	else {
		// Look at the identifier on the top of this
		token = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of the member in this class.");
		rhs = lmk_ast_getChildFrom(lhs->typeClass, token->value);

		// Keep this on top.
		LmkAst* parent;

		// If we did not find it like this...
		if(is_not_undefined(lmk_parser_classImplements(lhs->typeClass, str_clone("Box")))) {			
			// If this is not undefined.
			if(is_undefined(rhs)) {
				rhs = lmk_getSymbolByRaw(lhs->typeClass, token->value);

				// If we could not find this.
				if(is_not_undefined(rhs)) {
					// Then we can move forward.
					rhs = lmk_parseFunctionCallWithHint(this, context, rhs, lhs);
				}
			}

			else {
				// Then we need to do some modifications before hand.
				if(rhs->typeClass->type == LmkAstType_FunctionalType) {
					rhs = lmk_parseFunctionCallWithHint(this, context, rhs, lhs);
				}

				else {
					rhs = lmk_parseVariableWithHint(this, token, lhs->typeClass, rhs);
				}
			}

			// If we did not find it...
			if(is_undefined(rhs)) {
				// If the previous one did not have it... check inside the box.
				LmkAst* boxedType = lmk_vec_next(lhs->typeClass->template->children);

				if(is_undefined(boxedType)) {
					__lmkPrintError(this->file, "Critical error while unwrapping a Box type on line ??? in src/build/parser/class.c", lhs->line, lhs->column, true);
				}

				else {
					boxedType = boxedType->typeClass;
					classInQuestion = boxedType;
				}

				// If we have found this...
				rhs = lmk_ast_getChildFrom(boxedType, token->value);			

				// If this is not defined yet...
				if(is_undefined(rhs)) {
					rhs = lmk_getSymbolByRaw(boxedType, token->value);

					// If we could not find this.
					if(is_undefined(rhs)) {
						char buffer[1024];
						sprintf(buffer, "The class '%s' has no member named '%s'. This might be because the class either contains no such definitions or this member is private.", lmk_str_toCString(boxedType->alias), lmk_str_toCString(token->value));
						__lmkPrintError(this->file, buffer, token->line, token->column, true);
					}

					// Then we can move forward.
					rhs = lmk_parseFunctionCallWithHint(this, context, rhs, lhs);
				}

				else {
					// Then we need to do some modifications before hand.
					if(rhs->typeClass->type == LmkAstType_FunctionalType) {
						rhs = lmk_parseFunctionCallWithHint(this, context, rhs, lhs);
					}

					else {
						rhs = lmk_parseVariableWithHint(this, token, boxedType, rhs);
					}
				}

				// This is fair enough.
				parent = boxedType;
			}

			else {
				parent = lmk_getParentClass(this, rhs);
			}
		}

		else {
			if(is_undefined(rhs)) {
				rhs = lmk_getSymbolByRaw(lhs->typeClass, token->value);

				// If we could not find this.
				if(is_undefined(rhs)) {
					char buffer[1024];
					sprintf(buffer, "The class '%s' has no member named '%s'. This might be because the class either contains no such definitions or this member is private.", lmk_str_toCString(lhs->typeClass->alias), lmk_str_toCString(token->value));
					__lmkPrintError(this->file, buffer, token->line, token->column, true);
				}

				// Then we can move forward.
				rhs = lmk_parseFunctionCallWithHint(this, context, rhs, lhs);
			}

			else {
				// Then we need to do some modifications before hand.
				if(rhs->typeClass->type == LmkAstType_FunctionalType) {
					rhs = lmk_parseFunctionCallWithHint(this, context, rhs, lhs);
				}

				else {
					rhs = lmk_parseVariableWithHint(this, token, lhs->typeClass, rhs);
				}
			}

			// Now map a parent class to it.
			parent = lmk_getParentClass(this, rhs);
		}

		// This is fair.
		nextOne = rhs->typeClass;

		// If this is just the way it is...
		LmkAst* validProbe = lmk_ast_getChildFrom(parent, rhs->id);

		// This is fair enough.
		if(is_not_undefined(validProbe)) {
			LmkAst* correctNamespace = lmk_getParentNamespace(this, originalClass);
			LmkAst* argumentNamespace = lmk_getParentNamespace(this, lhs);

			if((validProbe->scope & LmkAstScope_Classified || validProbe->scope  & LmkAstScope_Exclusive)
				&& !lmk_str_equals(classInQuestion->alias, validProbe->context->alias)) {
				char buffer[1024];
				sprintf(buffer, "The class '%s' has no member named '%s'. This might be because the class either contains no such definitions or this member is private. (Pervert 👀)", lmk_str_toCString(parent->alias), lmk_str_toCString(rhs->id));
				printf("Failed: '%c%c' && ('%s' === '%s')\n",
					validProbe->scope & LmkAstScope_Internal ? 'i' : validProbe->scope & LmkAstScope_Declared ? 'd' : '?',
					validProbe->scope & LmkAstScope_Public ? 'p' : validProbe->scope & LmkAstScope_Classified ? 'c' : validProbe->scope & LmkAstScope_Exclusive? 'e' : '?',
					lmk_str_toCString(classInQuestion->alias), lmk_str_toCString(validProbe->context->alias)
				);
				printf("%s\n", lmk_ast_toString(classInQuestion)->raw);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}
		
			if((validProbe->scope & LmkAstScope_Internal) &&
				!lmk_str_equals(correctNamespace->alias, argumentNamespace->alias)) {
				char buffer[1024];
				sprintf(buffer, "The class '%s' has no member named '%s'. This might be because the class either contains no such definitions or this member is private. Are you a Pervert 👀?", lmk_str_toCString(parent->alias), lmk_str_toCString(rhs->id));
				printf("Failed: '%s' && ('%s' === '%s')\n\n",
					validProbe->scope & LmkAstScope_Internal ? "true" : "false",
					lmk_str_toCString(correctNamespace->id), lmk_str_toCString(argumentNamespace->id)
				);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}
		}

		// If this is a functional type... do nothing.
		if(rhs->typeClass->type == LmkAstType_FunctionalType) {}

		else if(!lmk_str_equals(rhs->id, id) && is_undefined(validProbe)) {
			char buffer[1024];
			sprintf(buffer, "The class '%s' has no member named '%s'. This might be because the class either contains no such definitions or this member is private.", lmk_str_toCString(parent->alias), lmk_str_toCString(rhs->id));
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}
	}

	if(groupedExpression) {
		lmk_parser_eat(this, TokenRParen, "a closing parenthesis to mark the ending of this grouped field");
	}

	// Fair enough.
	LmkAst* ast = lmk_ast_init(LmkAstType_ObjectReference);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->flags = rhs->flags | lhs->flags; // Sum up the right hand side and left hand side flags.
	ast->lhs = lhs;
	ast->id = id;
	ast->op = LmkAstOp_ObjectReference;
	ast->rhs = lmk_parseObjectReferenceFromClass(this, context, rhs, nextOne);
	ast->scope = ast->rhs->scope;
	ast->context = ast->rhs->context;
	ast->dataType = ast->rhs->dataType;
	ast->typeClass = ast->rhs->typeClass;
	ast->typeName = ast->rhs->typeName;
	ast->resolvedType = ast->rhs->resolvedType;

	// Return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_parseObjectReference(LmkParser* this, LmkAst* context, LmkAst* lhs) {
	return lmk_parseObjectReferenceFromClass(this, context, lhs, lhs->typeClass);
}

LmkAst* lmk_parseStructuralReferenceFromParent(LmkParser* this, LmkAst* context, LmkAst* lhs, LmkAst* ancestor) {
	// First, let's look at what is on top.
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkString* id = str_clone("$staticReference");
	LmkAst* nextAncestor = ancestor;

	if(token->type != TokenStaticReference) {
		return lhs; // Just return this if the next token is not a dot for the class.
	}

	// First... eat the dot for the class
	lmk_parser_eat(this, TokenStaticReference, "??? '::' in lmk_parser_parseStructuralReference(LmkParser*, LmkAst*, LmkAst*)");

	// Look at the identifier on the top of this
	token = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of the static member in this class or namespace.");

	// Fair...
	if(
		lhs->type != LmkAstType_Namespace && lhs->type != LmkAstType_ClassDefinition &&
		lhs->type != LmkAstType_BaseDefinition && lhs->type != LmkAstType_EnumDeclaration
	) {
		__lmkPrintError(this->file, "The left hand side does not denote any symbol that can contain static members", lhs->line, lhs->column, true);
	}

	// Now... parse the right hand side.
	LmkAst* parent = lmk_parser_getParentOrNamespace(this, lhs);

	// Something like that.
	LmkAst* rhs = lmk_ast_getChildFrom(lhs, token->value);

	// If we did not find it like this...
	if(is_undefined(rhs)) {
		rhs = lmk_getSymbolByRaw(lhs, token->value);

		// If we could not find this.
		if(is_undefined(rhs)) {
			char buffer[1024];
			sprintf(buffer, "The class or namespace '%s' has no static member named '%s'. This might be because the class or namespace either contains no such definitions or this member is private.", lmk_str_toCString(parent->alias), lmk_str_toCString(token->value));
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		// Then we can move forward.
		rhs = lmk_parseFunctionCallWithHint(this, context, rhs, null);
	} else
	
	// If this is not a class, base, or enum...
	if(
		rhs->type != LmkAstType_ClassDefinition && rhs->type != LmkAstType_BaseDefinition
		&& rhs->type != LmkAstType_EnumDeclaration
	) {
		// Then we need to do some modifications before hand.
		if(rhs->typeClass->type == LmkAstType_FunctionalType) {
			rhs = lmk_parseFunctionCallWithHint(this, context, rhs, null);
		}

		else {
			rhs = lmk_parseVariableWithHint(this, token, lhs, rhs);
		}
	}

	else {
		nextAncestor = rhs;
	}

	// If this is just the way it is...
	LmkAst* validProbe = lmk_ast_getChildFrom(parent, rhs->id);

	// This is fair enough.
	if(is_not_undefined(validProbe)) {
		LmkAst* correctNamespace = lmk_getParentNamespace(this, nextAncestor);
		LmkAst* argumentNamespace = lmk_getParentNamespace(this, context);

		if(nextAncestor->type == LmkAstType_Namespace) {
			if((validProbe->scope & LmkAstScope_Internal) 
				&& !lmk_str_equals(correctNamespace->alias, argumentNamespace->alias)) {
				char buffer[1024];
				sprintf(buffer, "The namespace '%s' has no static member named '%s'. This might be because the namespace either contains no such definitions or this member is private. (Pervert 👀)", lmk_str_toCString(parent->alias), lmk_str_toCString(rhs->id));
				printf("Failed: '%c%c' && ('%s' === '%s') from  %s\n",
					validProbe->scope & LmkAstScope_Internal ? 'i' : validProbe->scope & LmkAstScope_Declared ? 'd' : '?',
					validProbe->scope & LmkAstScope_Public ? 'p' : validProbe->scope & LmkAstScope_Classified ? 'c' : validProbe->scope & LmkAstScope_Exclusive? 'e' : '?',
					lmk_str_toCString(correctNamespace->alias), lmk_str_toCString(argumentNamespace->alias), lmk_str_toCString(validProbe->alias)
				);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}
		}

		else {
			// First, we test to see if this object is classified and they do NOT come from the same class.
			if((validProbe->scope & LmkAstScope_Classified || validProbe->scope  & LmkAstScope_Exclusive)
				&& !lmk_str_equals(ancestor->alias, validProbe->context->alias)) {
				char buffer[1024];
				sprintf(buffer, "The class '%s' has no static member named '%s'. This might be because the class either contains no such definitions or this member is private. (Pervert 👀)", lmk_str_toCString(parent->alias), lmk_str_toCString(rhs->id));
				printf("Failed: '%c%c' && ('%s' === '%s')\n",
					validProbe->scope & LmkAstScope_Declared ? 'd' : validProbe->scope & LmkAstScope_Internal ? 'i' : '?',
					validProbe->scope & LmkAstScope_Public ? 'p' : validProbe->scope & LmkAstScope_Classified ? 'c' : validProbe->scope & LmkAstScope_Exclusive? 'e' : '?',
					lmk_str_toCString(ancestor->alias), lmk_str_toCString(validProbe->context->alias)
				);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			if((validProbe->scope & LmkAstScope_Internal) &&
				!lmk_str_equals(correctNamespace->alias, argumentNamespace->alias)) {
				char buffer[1024];
				sprintf(buffer, "The class '%s' has no static member named '%s'. This might be because the class either contains no such definitions or this member is private. Are you a Pervert 👀?", lmk_str_toCString(parent->alias), lmk_str_toCString(rhs->id));
				printf("Failed: '%s' && ('%s' === '%s') from '%s'\n",
					validProbe->scope & LmkAstScope_Internal ? "true" : "false",
					lmk_str_toCString(correctNamespace->alias), lmk_str_toCString(argumentNamespace->alias), lmk_str_toCString(validProbe->alias)
				);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}
		}
	}

	// If this is functional... do not do anything.
	if(rhs->typeClass->type == LmkAstType_FunctionalType || str_equals_any(rhs->typeClass->alias, (char*[]) { "std::lmk::base::Runnable", "std::lmk::base::Stream"}, 2)) {}

	else if(!lmk_str_equals(rhs->id, id) && (is_undefined(validProbe) || !(validProbe->flags & LmkAstFlag_Static))) {
		char buffer[1024];
		sprintf(buffer, "The class or namespace '%s' has no static member named '%s'. This might be because the class or namespace either contains no such definitions or this member is private.", lmk_str_toCString(parent->alias), lmk_str_toCString(rhs->id));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Fair enough.
	LmkAst* ast = lmk_ast_init(LmkAstType_StaticReference);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->flags = rhs->flags | lhs->flags; // Sum up the right hand side and left hand side flags.
	ast->lhs = lhs;
	ast->op = LmkAstOp_StaticReference;
	ast->id = id;
	ast->rhs = lmk_parseStructuralReferenceFromParent(this, context, rhs, nextAncestor);
	ast->context = ast->rhs->context;
	ast->dataType = ast->rhs->dataType;
	ast->typeClass = ast->rhs->typeClass;
	ast->typeName = ast->rhs->typeName;
	ast->resolvedType = ast->rhs->resolvedType;

	// Return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_parseStructuralReference(LmkParser* this, LmkAst* context, LmkAst* lhs) {
	LmkAst* ancestor = lmk_parser_getParentOrNamespace(this, lhs);
	return lmk_parseStructuralReferenceFromParent(this, context, lhs, ancestor);
}

LmkAst* lmk_parser_classImplements(LmkAst* this, LmkString* name) {
	if(is_undefined(this->dependencies) || this->type != LmkAstType_ClassDefinition) {
		return undefined;
	}

	this->dependencies->cursor = 0;
	LmkAst* dependency = lmk_vec_next(this->dependencies);

	while(is_not_undefined(dependency)) {
		if(lmk_str_equals(dependency->id, name) || lmk_str_equals(dependency->raw, name)) {
			this->dependencies->cursor = 0;
			return dependency;
		}

		// Advance.
		dependency = lmk_vec_next(this->dependencies);
	}

	this->dependencies->cursor = 0;
	return undefined;
}

LmkAst* lmk_parser_parseFieldDeclaration(LmkParser* this, LmkAst* context) {
	// Now, for the next token in the token stream...
	LmkToken* token = lmk_parser_peek(this, 0);

	// This is a variable declaration.
	LmkAst* ast = lmk_ast_init(LmkAstType_VariableDeclaration);

	// Just to catch whatever comes next.
	token = lmk_parser_peek(this, 0);

	// If the next token is a final modifier...
	if(token->type == TokenFinal) {
		lmk_parser_eat(this, TokenFinal, "ERROR in lmk_parser_parseFieldDeclaration(LmkParser *, LmkAst *). Failed to eat the `final` token.");
		ast->flags |= LmkAstFlag_Final; // This is now final.
		token = lmk_parser_peek(this, 0); // Look ahead again.
	}

	// Yeah, locate and assign this.
	token = lmk_parser_eat(this, TokenIdentifier, "an identifier to accompany this field declaration");
	
	// Fair enough.
	ast->line = token->line;
	ast->column = token->column;
	ast->id = token->value; // Yeah, this is fair enough as our identifier.

	if(lmk_isDeclaredInScope(context, ast->id)) {
		lmk_terminateAlreadyDeclaredInScope(this, ast);
	}

	// The data type of this variable.
	LmkString* typeName = null;
	LmkString* dataType = null;
	LmkAst* typeClass = null; // Well... the class that represents the type of this variable.

	// Move to the next token.
	token = lmk_parser_peek(this, 0); // Look ahead by this much.

	// First, eat the colon token.
	lmk_parser_eat(this, TokenColon, "a colon before the type of this field");

	LmkAst* type = lmk_parser_parseTypeForDeclaration(this, context);
	typeName = type->typeName;
	dataType = type->dataType;
	typeClass = type->typeClass;

	// Move the token forward once more.
	token = lmk_parser_peek(this, 0);

	// Set the alias of this field.
	lmk_setAliasFromContext(this, context, ast);

	// Assign the data type, typename, operator, and type class to the abstract syntax tree.
	ast->dataType = dataType;
	ast->context = context;
	ast->typeName = typeName;
	ast->symbolType = LmkSymbolType_ClassField;
	ast->typeClass = typeClass;
	ast->index = context->variables++;

	// Add the ID of this field to the symbol table.
	lmk_table_insert(__compiler->symbolTable, ast->id, TypeString, (LmkMapValue) {.as_ref = ast->id});

	// Fair enough.
	if(typeClass->type == LmkAstType_FunctionalType) {
		ast->raw = lmk_str_cloneString(ast->id);
	}

	// Now, you can return the abstract syntax tree.
	lmk_parser_parseEndOfStatement(this);
	return ast;
}

LmkAst* lmk_parser_parseConstructor(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_eat(this, TokenDefault, "the 'default' keyword to define a constructor"); // Look to what is next.
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionDeclaration);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->flags = LmkAstFlag_Static;
	ast->context = context;
	ast->symbolType = LmkSymbolType_ClassField;
	ast->typeClass = context; // This is this one in and of itself.
	ast->children = lmk_vec_init(TypePointer);
	ast->children->mutable = true; // This should be editable.

	// For the parameters
	ast->lhs = lmk_ast_init(LmkAstType_Parametric);
	ast->lhs->line = token->line;
	ast->lhs->column = token->column;
	ast->lhs->mutable = false;
	ast->lhs->id = str_clone("$constructorParams");
	ast->lhs->context = ast;
	ast->lhs->children = lmk_vec_init(TypePointer);
	ast->lhs->children->mutable = true;

	// The fullname of the function that we use to keep track of overrides
	LmkString* uniqueID = lmk_str_init_sized(context->id->raw, true, context->id->length);

	// If this has a template expression bound to it...
	if(is_not_undefined(context->template)) {
		lmk_str_pushString(uniqueID, context->template->raw); // This is a part of your identifier. 
	}

	// Now we do this.
	ast->dataType = lmk_str_cloneString(context->alias);

	if(is_not_undefined(context->template)) {
		lmk_str_pushString(ast->dataType, context->template->raw);
	}

	ast->typeName = ast->dataType;

	lmk_str_push_char(uniqueID, '('); // Push the opening parenthesis

	// Eat the left parenthesis for the
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the argument list of this constructor");
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	// First, add the reference THIS reference
	LmkAst* thisRef = lmk_ast_init(LmkAstType_VariableDeclaration);
	thisRef->line = token->line;
	thisRef->column = token->column;
	thisRef->context = ast;
	thisRef->mutable = false;
	thisRef->scope = LmkAstScope_Local; // This is local to the function.
	thisRef->flags |= LmkAstFlag_Mutable;
	thisRef->id = str_clone("this");
	thisRef->index = context->variables++; // Do not forget to set this up.
	thisRef->dataType = lmk_str_cloneString(context->alias);
	thisRef->typeName = str_clone(lmk_getTypeName(this, context->id));
	thisRef->typeClass = context;
	lmk_setAliasFromContext(this, ast, thisRef);

	// This is fine too.
	lmk_ast_addChild(ast, thisRef); // Push this up to it.

	// While we are not at the end of this argument list... kind of.
	// While this is not the end of the arguments list.
	while(token->type != TokenRParen) {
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
		lmk_ast_addChild(ast->lhs, param);
	}

	// Now, we expect to
	lmk_parser_eat(this, TokenRParen, "a right parenthesis ')' to close up the list of parameters in the constructor declaration");

	// The identifier is the value of the token in question.
	lmk_str_push_char(uniqueID, ')'); // Push the closing parenthesis
	ast->id = uniqueID;
	ast->raw = lmk_str_cloneString(uniqueID);

	// If this has templates...
	if(is_not_undefined(context->template)) {
		lmk_str_replace(ast->raw, context->template->raw, str_clone(""));
	}

	// Set the alias
	lmk_setAliasFromContext(this, context, ast); // Set the identifier of the Alias of this function.

	// Now... push this alias to the symbol table.
	if(is_undefined(context->template)) {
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

	if(token->type == TokenArrow) {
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
			sprintf(buffer, "Unexpected type '%s' for the right hand side of a lambda constructor. Expected '%s'.", lmk_str_toCString(returnExpr->rhs->dataType), lmk_str_toCString(context->alias));
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		lmk_ast_addChild(ast, returnExpr);
	}

	else if(token->type == TokenSemicolon) {
		lmk_parser_eat(this, TokenSemicolon, "????");
	}

	else {

		// This is mutable.
		// Eat the closing brace.
		lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this constructor");

		// After eating the left brace... shift the token to the next one.
		token = lmk_parser_peek(this,  0);

		// While this is not a closing brace...
		while(token->type != TokenRBrace) {
			// Parse the statement in the constructor and then add it to the body of the constructor as a child.
			lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));

			// There might be a need for this so move the token forward by 1 context.
			token = lmk_parser_peek(this,  0);
		}

		// Eat the closing brace after we are done.
		lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this constructor");

		// There might be a need for this so move the token forward by 1 context.
		token = lmk_parser_peek(this,  0);
	}

	// After that... it is time to generate the return 
	LmkAst* returnExpr = lmk_parseVariableWithHint(this, token, context, thisRef);
	
	// Add the `return this;` statement automatically to the constructor.
	lmk_ast_addChild(ast, lmk_parser_makeReturnStatement(this, context, returnExpr));

	// Return this 
	return ast;
}

LmkAst* lmk_parseStatementInClass(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast;

	if(lmk_is_modifier_for_symbol(token)) {
		__LmkModifiers mods = lmk_getModifiersInClass(this);
		ast =  lmk_parseStatementInClass(this, context);

		// If this
		if(
			ast->flags & LmkAstFlag_Static && ast->type == LmkAstType_FunctionDeclaration
			&& !(ast->flags & LmkAstFlag_Static)
		) {
			__lmkPrintError(this->file, "Cannot modify an instance function as static", ast->line, ast->column, true);
		}

		if ((mods.flags & LmkAstFlag_Async || mods.flags & LmkAstFlag_AsyncStream || mods.flags & LmkAstFlag_AsyncVoid) && ast->type != LmkAstType_FunctionDeclaration) {
			__lmkPrintError(this->file, "Attempted to modify something that is not a function with the 'async' keyword.", token->line, token->column, true);
		}

		ast->flags |= mods.flags;
		ast->scope |= mods.scope;
	}

	else if(token->type == TokenDefault) {
		ast = lmk_parser_parseConstructor(this, context);
	}

	else if(token->type == TokenAnnotation) {
		Vec(LmkAst*)* attributes = lmk_parser_parseAttributes(this, context);
		ast = lmk_parseStatementInClass(this, context);
		ast->attributes = attributes;
	}

	else if(token->type == TokenFunction) {
		ast = lmk_parseFunctionDeclaration(this, context);
	}

	else if(token->type == TokenIdentifier) {
		ast = lmk_parser_parseFieldDeclaration(this, context);
	}

	else {
		ast = null;
		char buffer[4096];
		sprintf(buffer, "Unexpected token '%s' in a class body. Expected a function declaration with or without a defining body; or a field declaration.\nThe class ID is '%s'.", lmk_str_toCString(token->value), lmk_str_toCString(context->alias));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	if(!(ast->scope & LmkAstScope_Declared) && !(ast->scope & LmkAstScope_Internal)) {
		ast->scope |= context->scope; // Your scope now equals that of your parent.
	}

	if(!(ast->scope & LmkAstScope_Public || ast->scope & LmkAstScope_Exclusive || ast->scope & LmkAstScope_Classified)) {
		ast->scope |= LmkAstScope_Exclusive; // It shall default to exclusive.
	}

	return ast;
}

static LmkAst* lmk_class_makeField(LmkParser* this, LmkAst* context, char* id, LmkString* typename) {
	// The field to create.
	LmkAst* classField = lmk_ast_init(LmkAstType_VariableDeclaration);
	classField->line = context->line;
	classField->column = context->column;
	classField->context = context;
	classField->mutable = false;
	classField->scope = LmkAstScope_Exclusive | LmkAstScope_Internal; // This is local to the function.
	classField->flags = LmkAstFlag_Native | LmkAstFlag_Final | LmkAstFlag_Locked; // This is fair too.
	classField->id = str_clone(id);
	classField->index = context->variables++;

	if(str_equals(typename, "Self")) {
		classField->typeClass = context;
	}

	else {
		classField->typeClass = lmk_getClassDeclaration(this, context, typename);
	}

	classField->dataType = lmk_str_cloneString(classField->typeClass->alias);
	classField->typeName = classField->dataType;
	lmk_setAliasFromContext(this, context, classField);

	// Return the field.
	return classField;
}

LmkAst* lmk_parser_parseClassDeclaration(LmkParser* this, LmkAst* context) {
	lmk_parser_eat(this, TokenClass, "?? Failed to eat `class` keyword in itself ??");
	LmkToken* token = lmk_parser_peek(this, 0); // Look to what is next.

	if(token->type == TokenFunction) {
		token = lmk_parser_eat(this, TokenFunction, "could not eat the function keyword while parsing a class declaration");
	}

	else if(token->type == TokenTuple) {
		token = lmk_parser_eat(this, TokenTuple, "could not eat the tuple keyword while parsing its class declaration");
	}

	else {
		token = lmk_parser_eat(this, TokenIdentifier, "a valid identifier that denotes the name of this class that is being declared");
	}

	// Now... let us check this identifier to see if it is a reserved word and this declaration was not made inside the base namespace.
	if(!str_equals(context->alias, "std::lmk::base") && str_equals_any(token->value, (char*[]) {
		"Nullable",
		"InlinedInitialize",
		"Assignable",
		"Box",
		"Stream",
		"Runnable",
		"ObjectLifecycle",
		"Pointer",
		"Map",
		"KeyPair",
		"array",
		"boolean",
		"any",
		"float",
		"char",
		"long",
		"very_long",
		"very_precise",
		"byte",
		"int",
		"string",
		"Function",
		"Variable",
		"Type",
		"tuple",
		"fn",
	}, 25)) {
		char buffer[1024];
		snprintf(buffer, 1024, "Illegal identifier. The identifier '%s' is reserved for a Landmark type and is not allowed for use by extension.", token->value->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	LmkAst* ast = lmk_ast_init(LmkAstType_ClassDefinition);
	ast->line = token->line;
	ast->column = token->column;
	ast->children = lmk_vec_init(TypePointer);
	ast->children->mutable = true; // This should be editable.
	ast->id = lmk_str_cloneString(token->value);
	ast->mutable = false;
	ast->context = context;
	ast->raw = lmk_str_cloneString(token->value);

	// Set the alias of this class
	lmk_setAliasFromContext(this, context, ast);
	ast->typeClass = ast; // This is this one in and of itself.
	ast->dataType = lmk_str_cloneString(ast->alias);
	ast->typeName = str_clone(lmk_getTypeName(this, str_clone("object_i")));

	if(lmk_isDeclaredInScope(context, ast->id)) {
		lmk_terminateAlreadyDeclaredInScope(this, ast);
	}

	// Look to what is next...
	token = lmk_parser_peek(this, 0);

	// If this is a template type...
	if(token->type == TokenLesser) {
		ast->template = lmk_parser_parseTemplateDeclaration(this, context);
		token = lmk_parser_peek(this, 0); // GO ahead one more time
		lmk_str_pushString(ast->dataType, ast->template->raw);
		ast->unsatisfiedTemplates = ast->template->children->length;
	}

	else {
		lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});
	}

	// If this is the byte type
	if(str_equals(ast->id, "any")) {
		// Do this one too.
		LmkAst* string = lmk_ast_getChildFrom(context, str_clone("string"));

		// IF we did not find it.
		if(is_undefined(string)) {
			__lmkPrintError(this->file, "The 'string' type must be declared before the 'int' type and after the 'byte' type", ast->line, ast->column, true);
		}

		// Bind the ID field here
		lmk_ast_addChild(string, lmk_class_makeField(this, string, "__id", str_clone("int")));
	}

	// If this is an integer
	if(str_equals(ast->id, "int")) {
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__name", str_clone("string")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__uid", str_clone("string")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__alias", str_clone("string")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__id", str_clone("Self")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__type", str_clone("Type")));

		lmk_table_insert(__compiler->symbolTable, str_clone("__name"), TypeString, (LmkMapValue) {.as_ref = null});
		lmk_table_insert(__compiler->symbolTable, str_clone("__uid"), TypeString, (LmkMapValue) {.as_ref = null});
		lmk_table_insert(__compiler->symbolTable, str_clone("__alias"), TypeString, (LmkMapValue) {.as_ref = null});
		lmk_table_insert(__compiler->symbolTable, str_clone("__id"), TypeString, (LmkMapValue) {.as_ref = null});
		lmk_table_insert(__compiler->symbolTable, str_clone("__type"), TypeString, (LmkMapValue) {.as_ref = null});
	}

	// If this is a string.
	else if(str_equals(ast->id, "string")) {
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__name", str_clone("Self")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__uid", str_clone("Self")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__alias", str_clone("Self")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__type", str_clone("Type")));
	}

	// If this is not a reflection type.
	else if(!str_equals_any(ast->id, (char*[]){ "Function", "Type", "Variable" }, 3)) {
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__name", str_clone("string")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__uid", str_clone("string")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__alias", str_clone("string")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__id", str_clone("int")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__type", str_clone("Type")));
	}

	// If this lacks its own body...
	if(token->type == TokenSemicolon) {
		lmk_parser_eat(this, TokenSemicolon, "Huh... could not eat the semicolon when declaring a class. How strange.");
	}

	// Then we expect to see an opening brace
	else {
		// First eat the opening brace...
		lmk_parser_eat(this, TokenLBrace, "a left curly brace '{' to mark the start of the body of this class");
		token = lmk_parser_peek(this, 0); // Advance like this.

		// While this is not at the end
		while(token->type != TokenRBrace) {
			LmkAst* statement = lmk_parseStatementInClass(this, ast); // First, parse this statement

			// Add this statement to this guy.
			lmk_ast_addChild(ast, statement);

			// Then... look ahead.
			token = lmk_parser_peek(this, 0);
		}

		// After everything eat the closing curly brace
		lmk_parser_eat(this, TokenRBrace, "a right curly brace '}' to mark the end of the body of this class declaration");
	}

	return ast;
}
#include <lmc/parser.h>
#include <lmk/console.h>
#include <lmc/build.h>

LmkAst* lmk_parser_parseAttribute(LmkParser* this, LmkAst* context) {
	lmk_parser_eat(this, TokenAnnotation, "the annotation token '#' to signify that this is an attribute utilization");
	LmkToken* token = lmk_parser_eat(this, TokenIdentifier, "an identifier for an attribute or the namespace it comes from");

	// This is the declaration of the abstract syntax tree.
	LmkAst* ast = lmk_ast_init(LmkAstType_Annotation);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->context = context;
	ast->raw = token->value;

	// Initialize the parameters.
	ast->lhs = lmk_ast_init(LmkAstType_Parametric);
	ast->lhs->line = token->line;
	ast->lhs->column = token->column;
	ast->lhs->mutable = false;
	ast->lhs->id = str_clone("$annotationArgs");
	ast->lhs->context = ast;
	ast->lhs->children = lmk_vec_init(TypePointer);
	ast->lhs->children->mutable = true;

	// Now... look ahead again
	token = lmk_parser_peek(this, 0);

	// Now... we try to look for an attribute declaration that features this.
	LmkString* uniqueID = lmk_str_init(null, true);

	// Mark the parent attribute.
	LmkAst* attribute;

	// Now... let's eat the left parenthesis
	if(token->type == TokenStaticReference) {
		// Fetch the namespace.
		LmkAst* ns = lmk_parser_getSymbolById(this, context, ast->raw);

		// Consume the static reference operator.
		lmk_parser_eat(this, TokenStaticReference, "BOO!!!!");

		// If this is not a namespace... shout the shit out of everywhere.
		if(is_undefined(ns) && ns->type != LmkAstType_Namespace) {
			char buffer[1024];
			snprintf(buffer, 1024, "The identifier '%s' does not belong to any known namespace. This might be because you did not perform this import by an alias or you wrote the wrong identifier.", ast->raw->raw);
			__lmkPrintError(this->file, buffer, ast->line, ast->column, true);
		}

		// This is fair enough
		ast->raw = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of the attribute we want to utilize")->value;

		// This is the attribute we want.
		attribute = lmk_getClassDeclaration(this, ns, ast->raw);
	}

	else {
		attribute = lmk_getClassDeclaration(this, context, ast->raw);
	}

	// Now push this name...
	lmk_str_pushString(uniqueID, ast->raw);

	// If this is not undefined.
	if(is_undefined(attribute) || attribute->type != LmkAstType_AttributeDefinition) {
		char buffer[1024];
		snprintf(buffer, 1024, "There is no attribute declared at the scope with the name '%s'. This might be because you forgot to import a specific file or it might be because it is undefined.", ast->raw->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Moving forward, let's try to think about something for a minute.
	lmk_str_push_char(uniqueID, '(');
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis '(' to signify the start of the argument list for this attribute constructor");

	// Look ahead one time.
	token = lmk_parser_peek(this, 0);

	// While this is not at its end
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
		param->flags |= flags;

		// If this is not a variable declaration
		if(param->resolvedType != LmkAstType_VariableDeclaration 
			&& param->resolvedType != LmkAstType_Identifier
			&& param->resolvedType != LmkAstType_FunctionCall 
			&& param->resolvedType != LmkAstType_FunctionDeclaration 
			&& param->symbolType != LmkSymbolType_Literal) {
			__lmkPrintError(this->file, "Invalid parameter value type for an attribute decorator. Expected a variable, field, function call, or function declaration.", token->line, token->column, true);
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

	// This is fair.
	LmkAst* function = lmk_ast_getChildFrom(attribute, uniqueID);

	// Looking for this one.
	if(is_undefined(function)) {
		__lmkPrintError(this->file, "We could not locate any function or constructor defined at this scope with the matching identifier.", token->line, token->column, true);
		return ast;
	}

	else {
		ast->dataType = function->dataType;
		ast->typeClass = function->typeClass;
		ast->typeName = function->typeName;
		ast->alias = function->alias;
		ast->rhs = function;
	}

	// Return this abstract syntax tree.
	return ast;
}

Vec(LmkAst*)* lmk_parser_parseAttributes(LmkParser* this, LmkAst* context) {
	Vec(LmkAst*)* attributes = lmk_vec_init(TypePointer);
	attributes->mutable = true;
	LmkToken* token = lmk_parser_peek(this, 0);

	// While this is an annotation.
	while(token->type == TokenAnnotation) {
		// Add this single attribute to the list of attributes.
		lmk_vec_push(attributes, lmk_parser_parseAttribute(this, context));

		// Look forward again.
		token = lmk_parser_peek(this, 0);
	}

	// Return the attributes.
	return attributes;	
}

LmkAst* lmk_parser_parseAttributeConstructor(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_eat(this, TokenDefault, "the 'default' keyword to define a constructor"); // Look to what is next.
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionDeclaration);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->flags = LmkAstFlag_Static;
	ast->context = context;
	ast->typeClass = context; // This is this one in and of itself.
	ast->dataType = context->alias;
	ast->typeName = context->typeName;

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
	lmk_str_push_char(uniqueID, '('); // Push the opening parenthesis

	// Eat the left parenthesis for the
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the argument list of this constructor");
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	if(true) {
		// Push the `this` identifier...
		LmkAst* thisRef = lmk_ast_init(LmkAstType_VariableDeclaration);
		thisRef->line = token->line;
		thisRef->column = token->column;
		thisRef->context = ast;
		thisRef->mutable = false;
		thisRef->scope = LmkAstScope_Local; // This is local to the function.
		thisRef->flags |= LmkAstFlag_Mutable;
		thisRef->id = str_clone("this");
		thisRef->dataType = lmk_str_cloneString(context->alias);
		thisRef->typeName = str_clone(lmk_getTypeName(this, context->id));
		thisRef->typeClass = lmk_getClassDeclaration(this, context, str_clone("any"));
		lmk_setAliasFromContext(this, ast, thisRef);

		// This is fine too.
		lmk_ast_addChild(ast->lhs, thisRef); // Push this up to it.
	}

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
	lmk_setAliasFromContext(this, context, ast); // Set the identifier of the Alias of this function.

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

	if(token->type == TokenSemicolon) {
		lmk_parser_eat(this, TokenSemicolon, "????");
	}

	else {
		ast->children = lmk_vec_init(TypePointer);
		ast->children->mutable = true; // This should be editable.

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

		// Now... emit the return instruction.
		

		// There might be a need for this so move the token forward by 1 context.
		token = lmk_parser_peek(this,  0);
	}

	// Fair enough.
	lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});

	// Return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_parseAttributeDeclaration(LmkParser* this, LmkAst* context) {
	lmk_parser_eat(this, TokenAttribute, "failed to eat 'attr' in declaration of an attribute.");	
	LmkToken* token = lmk_parser_eat(this, TokenIdentifier, "an identifier that represents the name of this attribute");

	// This is fair enough
	LmkAst* ast = lmk_ast_init(LmkAstType_AttributeDefinition);
	ast->line = token->line;
	ast->column = token->column;
	ast->context = context;
	ast->mutable = false;
	ast->children = lmk_vec_init(TypePointer);
	ast->children->mutable = true;

	// Fair enough... let's talk about it.
	ast->id = token->value;
	lmk_setAliasFromContext(this, context, ast);

	// This is fair enough.
	lmk_parser_eat(this, TokenLBrace, "an opening brace '{' to start the body of this attribute declaration.");

	// Move forward.
	token = lmk_parser_peek(this, 0);

	// This... is interesting.
	while(token->type != TokenRBrace) {
		// This is fine too.
		lmk_ast_addChild(ast, lmk_parser_parseAttributeConstructor(this, ast));

		// Look ahead when you're done.
		token = lmk_parser_peek(this, 0);
	}

	// A closing brace to start the body of this attribute declaration
	lmk_parser_eat(this, TokenRBrace, "an closing brace '}' to start the body of this attribute declaration");
	lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});

	// Return this attribute declaration. Easy, write?
	return ast;
}
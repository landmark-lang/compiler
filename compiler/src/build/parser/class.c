#include <lmc/parser.h>
#include <lmk/console.h>

LmkAst* lmk_parser_classImplements(LmkAst* this, LmkString* name) {
	if(is_undefined(this->dependencies)) {
		return undefined;
	}
	
	LmkAst* dependency = lmk_vec_next(this->dependencies);

	while(is_not_undefined(dependency)) {
		if(lmk_str_equals(dependency->id, name)) {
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
	LmkToken* token = lmk_parser_eat(this, TokenIdentifier, "a valid identifier that denotes the field that is being parsed"); // Look to what is next.
	LmkAst* ast = lmk_ast_init(LmkAstType_VariableDeclaration);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	return ast;
}

LmkAst* lmk_parser_parseConstructor(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_eat(this, TokenDefault, "the 'default' keyword to define a constructor"); // Look to what is next.
	int index = 0;
	LmkAst* ast = lmk_ast_init(LmkAstType_Constructor);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->children = lmk_vec_init(Pointer);
	ast->children->mutable = true; // This should be editable.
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
	ast->lhs->children = lmk_vec_init(Pointer);
	ast->lhs->children->mutable = true;

	// The fullname of the function that we use to keep track of overrides
	LmkString* uniqueID = lmk_str_init_sized(context->id->raw, true, context->id->length);
	lmk_str_push_char(uniqueID, '('); // Push the opening parenthesis

	// Eat the left parenthesis for the 
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the argument list of this constructor");
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	// While we are not at the end of this argument list... kind of.
	// While this is not the end of the arguments list.
	while(token->type != TokenRParen) {
		// If we have found an instance reference...
		if(index == 0 && (token->type == TokenMutable || token->type == TokenThis)) {
			// Declare the AST for this parameter.
			LmkAst* param = lmk_ast_init(LmkAstType_InstanceReference);
			param->line = token->line;
			param->column = token->column;
			param->context = ast;
			param->mutable = false;
			param->scope = LmkAstScope_Local; // This is local to the function.

			// If this all just happens to be fine...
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

			// Eat the this keyword
			lmk_parser_eat(this, TokenThis, "the 'this' keyword to refer to the contextual instance of the class or base it resides in");
			token = lmk_parser_peek(this,  0); // GO to the top now.

			// This is fine too.
			lmk_str_pushString(uniqueID, context->alias);
			lmk_vec_push(ast->lhs->children, param); // Push this up to it.

			// If we find a comma...
			if(token->type == TokenComma) {
				// Push the comma too.
				lmk_str_push(uniqueID, ", ");

				// Eat the comma
				lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.\n");
			}
		}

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

	if(token->type == TokenArrow) {
		// Eat the arrow token
		token = lmk_parser_eat(this, TokenArrow, "??? Could not eat the Arrow Token in Constructor Declaration ???");

		// Create a return expression since it is just syntactic sugar for a return statement.
		LmkAst* result = lmk_parseStatementInFunction(this, context);

		// What we tie into it.
		LmkAst* returnExpr;
		
		if(is_not_undefined(result) && str_equals(result->typeName, "function")) {
			returnExpr = result;
		}

		else {
			returnExpr = lmk_ast_init(LmkAstType_Statement);
			returnExpr->line = token->line;
			returnExpr->column = token->column;
			returnExpr->mutable = false;
			returnExpr->symbolType = LmkSymbolType_Expression;
			returnExpr->op = 0;
			returnExpr->directive = LmkAstDirective_Return;
			returnExpr->rhs = result;
		}

		// If the value you find there somehow is not what we expected...
		if(!lmk_str_equals(returnExpr->rhs->dataType, context->alias)) {
			char buffer[2048];
			sprintf(buffer, "Unexpected type '%s' for the right hand side of a lambda constructor. Expected '%s'.", lmk_str_toCString(returnExpr->rhs->dataType), lmk_str_toCString(context->alias));
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		lmk_ast_addChild(ast, returnExpr);
	}

	else {
		
	}

	return ast;
}

LmkAst* lmk_parseStatementInClass(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);

	if(lmk_is_modifier_for_symbol(token)) {
		__LmkModifiers mods = lmk_getModifiersInClass(this);
		LmkAst* ast =  lmk_parseStatementInClass(this, context);
		ast->flags |= mods.flags;
		ast->scope |= mods.scope;
		return ast;
	}

	else if(token->type == TokenDefault) {
		return lmk_parser_parseConstructor(this, context);
	}

	else if(token->type == TokenAnnotation) {
		Vec(LmkAst*)* attributes = lmk_parser_parseAttributes(this, context);
		LmkAst* ast = lmk_parseStatementInClass(this, context);
		ast->attributes = attributes;
		return ast;
	}

	else if(token->type == TokenFunction) {
		return lmk_parseFunctionDeclaration(this, context);
	}

	else {
		char buffer[4096];
		sprintf(buffer, "Unexpected token '%s' in a class body. Expected a function declaration with or without a defining body; or a field declaration.\nThe class ID is '%s'.", lmk_str_toCString(token->value), lmk_str_toCString(context->alias));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	return null;
}

LmkAst* lmk_parser_parseClassDeclaration(LmkParser* this, LmkAst* context) {
	lmk_parser_eat(this, TokenClass, "?? Failed to eat `class` keyword in itself ??"); 
	LmkToken* token = lmk_parser_peek(this, 0); // Look to what is next.

	if(token->type == TokenFunction) {
		token = lmk_parser_eat(this, TokenFunction, "could not eat the function keyword while parsing a class declaration");
	}

	else {
		token = lmk_parser_eat(this, TokenIdentifier, "a valid identifier that denotes the name of this class that is being declared");
	}	

	LmkAst* ast = lmk_ast_init(LmkAstType_ClassDefinition);
	ast->line = token->line;
	ast->column = token->column;
	ast->children = lmk_vec_init(Pointer);
	ast->children->mutable = true; // This should be editable.
	ast->id = token->value;
	ast->mutable = false;
	ast->context = context;

	// Set the alias of this class
	lmk_setAliasFromContext(this, context, ast);
	ast->typeClass = ast; // This is this one in and of itself.
	ast->dataType = ast->alias;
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
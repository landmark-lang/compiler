#include <lmc/parser.h>
#include <lmk/console.h>

LmkAst* lmk_parseStatementInBase(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);

	if(lmk_is_modifier_for_symbol(token)) {
		__LmkModifiers mods = lmk_getModifiersInClass(this);
		LmkAst* ast =  lmk_parseStatementInBase(this, context);
		ast->flags |= mods.flags;
		ast->scope |= mods.scope;
		return ast;
	}

	else if(token->type == TokenAnnotation) {
		Vec(LmkAst*)* attributes = lmk_parser_parseAttributes(this, context);
		LmkAst* ast = lmk_parseStatementInBase(this, context);
		ast->attributes = attributes;
		return ast;
	}

	else if(token->type == TokenFunction || token->type == TokenRunnable) {
		return lmk_parseFunctionDeclaration(this, context);
	}

	else {
		char buffer[4096];
		sprintf(buffer, "Unexpected token '%s' in a base body. Expected a function or runnable declaration with or without a defining body.", lmk_str_toCString(token->value));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	return null;
}

LmkAst* lmk_parser_parseBaseImplementation(LmkParser* this, LmkAst* context) {
	// First, eat the use token
	lmk_parser_eat(this, TokenUse, "??? USE ????");

	// Look at the next token
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this is no identifier...
	if(token->type != TokenIdentifier) {
		// Force it to show the error using this means.
		lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of a base when used 'on' a class and one of the internal regional attributes when used 'on' an attribute");
	}

	// Initialize the AST... mostly.
	LmkAst* ast = lmk_ast_init(LmkAstType_BaseImplementation);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->typeName = str_clone("$implementation");
	ast->dataType = ast->typeName;
	ast->context = context;
	ast->typeClass = lmk_getClassDeclaration(this, context, token->value);

	// If this symbol does not exist.
	if(is_undefined(ast->typeClass)) {
		char buffer[1024];
		sprintf(buffer, "Unexpected identifier '%s'. There is no symbol defined in this context with that identifier.", lmk_str_toCString(token->value));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// If this is not a base definition....
	if(ast->typeClass->type != LmkAstType_BaseDefinition) {
		char buffer[1024];
		sprintf(buffer, "Unexpected identifier '%s'. That symbol name does not denote a base therefore it cannot be utilized in a use-on block.", lmk_str_toCString(token->value));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Now, for base implementation....
	ast->id = token->value; // The ID of the base we want to implement goes like this....
	lmk_setAliasFromContext(this, context, ast); // Assign it the alias it deserves.

	// Fair enough, we made it this far.
	ast->importedDirectly = false;

	// Now... we fetch this typename
	LmkAst* base = lmk_parser_parseTypeForDeclaration(this, context);

	// Return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_parseBaseDeclaration(LmkParser* this, LmkAst* context) {
	lmk_parser_eat(this, TokenBase, "?? Failed to eat `base` keyword in itself ??"); 
	LmkToken* token = lmk_parser_eat(this, TokenIdentifier, "a valid identifier that denotes the name of this base that is being declared"); // Look to what is next.

	LmkAst* ast = lmk_ast_init(LmkAstType_BaseDefinition);
	ast->line = token->line;
	ast->column = token->column;
	ast->context = context;
	ast->children = lmk_vec_init(Pointer);
	ast->children->mutable = true; // This should be editable.
	ast->id = token->value;
	ast->mutable = false;

	// Set the alias of this base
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
		lmk_parser_eat(this, TokenSemicolon, "Huh... could not eat the semicolon when declaring a base. How strange.");
	}

	// Then we expect to see an opening brace
	else {
		// First eat the opening brace...
		lmk_parser_eat(this, TokenLBrace, "a left curly brace '{' to mark the start of the body of this base");
		token = lmk_parser_peek(this, 0); // Advance like this.

		// While this is not at the end
		while(token->type != TokenRBrace) {
			LmkAst* statement = lmk_parseStatementInBase(this, ast); // First, parse this statement
			
			// Add this statement to this guy.
			lmk_ast_addChild(ast, statement);

			// Then... look ahead.
			token = lmk_parser_peek(this, 0);
		}


		// After everything eat the closing curly brace
		lmk_parser_eat(this, TokenRBrace, "a right curly brace '}' to mark the end of the body of this base declaration");
	}

	return ast;
}
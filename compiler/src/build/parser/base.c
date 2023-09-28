#include <lmc/parser.h>
#include <lmk/console.h>
#include <lmc/build.h>

LmkAst* lmk_parseStatementInBase(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast;

	if(lmk_is_modifier_for_symbol(token)) {
		__LmkModifiers mods = lmk_getModifiersInClass(this);
		ast =  lmk_parseStatementInBase(this, context);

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

		// If this is not fair enough
		ast->flags |= mods.flags;
		ast->scope |= mods.scope;
	}

	else if(token->type == TokenAnnotation) {
		Vec(LmkAst*)* attributes = lmk_parser_parseAttributes(this, context);
		ast = lmk_parseStatementInBase(this, context);
		ast->attributes = attributes;
	}

	else if(token->type == TokenFunction) {
		ast = lmk_parseFunctionDeclaration(this, context);
	}

	else {
		ast = null;
		char buffer[4096];
		sprintf(buffer, "Unexpected token '%s' in a base body. Expected a function declaration with or without a defining body.", lmk_str_toCString(token->value));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	if(!(ast->scope & LmkAstScope_Declared || ast->scope & LmkAstScope_Internal)) {
		ast->scope |= LmkAstScope_Declared; // It shall default to declared.
	}

	if(!(ast->scope & LmkAstScope_Public || ast->scope & LmkAstScope_Exclusive || ast->scope & LmkAstScope_Classified)) {
		ast->scope |= LmkAstScope_Exclusive; // It shall default to exclusive.
	}

	return ast;
}

LmkAst* lmk_parseStatementInBaseImplementation(LmkParser* this, LmkAst* class, LmkAst* base) {
	return lmk_parseStatementInClass(this, class);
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
	ast->raw = lmk_str_cloneString(token->value);

	// If this symbol does not exist.
	if(is_undefined(ast->typeClass)) {
		char buffer[1024];
		sprintf(buffer, "Unexpected identifier '%s'. There is no symbol defined in this context with that identifier that denotes a base.", lmk_str_toCString(token->value));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// If this is not a base definition....
	if(ast->typeClass->type != LmkAstType_BaseDefinition) {
		char buffer[1024];
		sprintf(buffer, "Unexpected identifier '%s'. That symbol name does not denote a base therefore it cannot be utilized in a use-on block. The type-code is %u", lmk_str_toCString(token->value), ast->typeClass->type);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Now, for base implementation....
	ast->id = token->value; // The ID of the base we want to implement goes like this....
	lmk_setAliasFromContext(this, context, ast); // Assign it the alias it deserves.

	// Fair enough, we made it this far.
	ast->importedDirectly = false;

	// Now... we fetch this typename
	LmkAst* base = lmk_parser_parseTypeForDeclaration(this, context);

	// Next... eat the on Token
	lmk_parser_eat(this, TokenOn, "the 'on' token that usually accompanies the use in the use-on syntax. This is supposed to come before the class which we are using this base for.");

	// Parse this for declaration.
	LmkAst* class = lmk_parser_parseTypeForDeclaration(this, context);

	// If these do not have the same number of unsatisfied templates and the base has any templates
	if(is_not_undefined(class->typeClass->template) 
		 && class->typeClass->unsatisfiedTemplates != base->typeClass->unsatisfiedTemplates
		 && base->typeClass->unsatisfiedTemplates != 0) {
		char buffer[1024];
		snprintf(buffer, 1024, "The base '%s' does not have the name number of unsatisfied template types with the class '%s' in this base implementation (found %u but expected %u). When handling generic types,  not only must the base must have the same number of unsatisfied generic types with the class but it is also required that the names of the generic types in the base match that used when declaring the class as applicable.", base->typeClass->alias->raw, class->typeClass->alias->raw, base->typeClass->unsatisfiedTemplates, class->typeClass->unsatisfiedTemplates);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);		
	}

	// The former version of the LHS
	LmkAst* __old = class->typeClass->lhs;

	// While we parse an implementation, we always assign the LHS of the class to the base.
	class->typeClass->lhs = base->typeClass; // To assist when parsing the implementation
	
	// If this has not yet been initialized.
	if(is_undefined(class->typeClass->dependencies)) {
		class->typeClass->dependencies = lmk_vec_init(TypePointer);
	}

	// Make this mutable
	class->typeClass->dependencies->mutable = true;

	// If this is the box type you are trying to override...
	if(str_equals(base->typeClass->alias, lmk_getTypeName(this, str_clone("Box"))) 
		&& (is_undefined(class->typeClass->template) || class->typeClass->template->children->length != 1)) {
		__lmkPrintError(this->file, "No class is allowed to inherit from the Box type if it is not a generic class that has just 1 overridable type.", token->line, token->column, true);
	}

	// Look at what we have on top.
	token = lmk_parser_peek(this, 0);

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
			LmkAst* statement = lmk_parseStatementInBaseImplementation(this, class->typeClass, base->typeClass); // First, parse this statement
			
			// Add this statement to this guy.
			lmk_ast_addChild(class->typeClass, statement);

			// Then... look ahead.
			token = lmk_parser_peek(this, 0);
		}

		// After everything... we iterate on each child inside the base to confirm if it was implemented.
		LmkAst* basic = lmk_vec_next(base->typeClass->children);

		while(is_not_undefined(basic)) {
			// If the class did not implement this particular one...
			if(is_undefined(lmk_ast_getSymbolById(class->typeClass, basic->id))) {
				// If no body was made for this base
				if(is_undefined(basic->children)) {
					char buffer[2048];
					sprintf(buffer, "The function '%s' does not have a default implementation in the base '%s'. Therefore, it MUST be overriden.", lmk_str_toCString(basic->id), lmk_str_toCString(base->typeClass->alias));
					__lmkPrintError(this->file, buffer, basic->line, basic->column, true);
				}

				// Otherwise... we just pump it in as is.
				lmk_ast_addChild(class->typeClass, basic);
			}

			// Advance...
			basic = lmk_vec_next(base->typeClass->children);
		}

		// Reset the cursor
		base->typeClass->children->cursor = 0;
	

		// After everything eat the closing curly brace
		lmk_parser_eat(this, TokenRBrace, "a right curly brace '}' to mark the end of the body of this base declaration");
	}

	// Add this as a dependency so we can keep track of our dependencies.
	lmk_ast_addDependency(class->typeClass, base->typeClass);

	// Yeah, go back to being undefined since you were always that way.
	class->typeClass->lhs = __old;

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
	ast->children = lmk_vec_init(TypePointer);
	ast->children->mutable = true; // This should be editable.
	ast->id = token->value;
	ast->mutable = false;
	ast->raw = lmk_str_cloneString(token->value);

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
		ast->unsatisfiedTemplates = ast->template->children->length;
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

	// If this is kind of good
	if(is_undefined(ast->template)) {
		lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});
	}

	return ast;
}
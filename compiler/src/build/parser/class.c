#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

static LmkAst* lmk_class_makeField(LmkParser* this, LmkAst* context, char* id, LmkString* typename) {
	// The field to create.
	LmkAst* classField = lmk_ast_init(AST_VariableDeclaration, context, 1, 1, context->source);
	classField->scope = ASTScope_Exclusive | ASTScope_Internal; // This is local to the function.
	classField->flags = ASTFlag_Final | ASTFlag_Locked; // This is fair too.
	classField->id = str_clone(id);
	classField->value.asVariable->location = context->value.asClass->fields++;

	// If this is a call to self...
	if(str_equals(typename, "Self")) {
		classField->value.asVariable->typeClass = context;
	}

	// Then we good.
	else {
		classField->value.asVariable->typeClass = lmk_parser_getClassDeclaration(this, context, typename);
	}

	classField->value.asVariable->typename = lmk_str_cloneString(classField->value.asVariable->typeClass->alias);
	lmk_parser_setAliasFromContext(this, context, classField);

	// Return the field.
	return classField;
}

LmkAst* lmk_parser_parseClassDeclaration(LmkParser* this, LmkAst* context) {
	// First, eat the class token.
	lmk_parser_eat(this, TokenClass, "the `class` token to signify the start of the declaration of a class");

	// Second, declare the AST.
	LmkToken* token = lmk_parser_peek(this, 0);

	// This is fair enough.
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
		snprintf(buffer, 1024, "Illegal identifier. The identifier '%s' is reserved for a Landmark type and is not allowed for use by a user-level app or library.", token->value->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Initialize the AST.
	LmkAst* ast = lmk_ast_init(AST_ClassDeclaration, context, token->line, token->column, context->source);
	ast->id = lmk_str_cloneString(token->value);
	lmk_parser_setAliasFromContext(this, context, ast); // Set the alias of this class.

	//* The tag of this class is the value we see next.
	ast->value.asClass->tag = token->value;

	// This is fair enough.
	// Look to what is next...
	token = lmk_parser_peek(this, 0);

	//* If this is a template type...
	if(token->type == TokenLesser) {
		ast->value.asClass->template = lmk_parser_parseTemplateDeclaration(this, context);
		lmk_str_pushString(ast->alias, ast->value.asClass->template->value);
		token = lmk_parser_peek(this, 0); // GO ahead one more time
	}

	else {
		//* If this has no templates, go ahead and put this in the symbol table.
		lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});
	}

	//? If this is the any type
	if(str_equals(ast->id, "any")) {
		//* Find the string class.
		LmkAst* string = lmk_ast_getChild(context, str_clone("string"), false);

		//! IF we did not find it.
		if(is_undefined(string)) {
			__lmkPrintError(this->file, "The 'string' type must be declared before the 'int' type and after the 'byte' type", ast->line, ast->column, true);
		}

		//* Bind the ID field of the string class here because by now it should have been declared.
		lmk_ast_addChild(string, lmk_class_makeField(this, string, "__id", str_clone("int")));
	}

	//? If this is the integer class...
	if(str_equals(ast->id, "int")) {
		//* Add the runtime reflection information.
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__name", str_clone("string")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__uid", str_clone("string")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__alias", str_clone("string")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__id", str_clone("Self")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__type", str_clone("Type")));

		//* Put all these inside of the symbol table once.
		lmk_table_insert(__compiler->symbolTable, str_clone("__name"), TypeString, (LmkMapValue) {.as_ref = null});
		lmk_table_insert(__compiler->symbolTable, str_clone("__uid"), TypeString, (LmkMapValue) {.as_ref = null});
		lmk_table_insert(__compiler->symbolTable, str_clone("__alias"), TypeString, (LmkMapValue) {.as_ref = null});
		lmk_table_insert(__compiler->symbolTable, str_clone("__id"), TypeString, (LmkMapValue) {.as_ref = null});
		lmk_table_insert(__compiler->symbolTable, str_clone("__type"), TypeString, (LmkMapValue) {.as_ref = null});
	}

	// If this is a string.
	else if(str_equals(ast->id, "string")) {
		//* If this is the string type...
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__name", str_clone("Self")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__uid", str_clone("Self")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__alias", str_clone("Self")));
		lmk_ast_addChild(ast, lmk_class_makeField(this, ast, "__type", str_clone("Type")));
	}

	// If this is not a reflection type.
	else if(!str_equals_any(ast->id, (char*[]){ "Function", "Type", "Variable" }, 3)) {
		//* You can add the reflection API variables.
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
			LmkAst* statement = lmk_parser_parseClassBody(this, ast); // First, parse this statement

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

LmkAst* lmk_parser_parseClassBody(LmkParser* this, LmkAst* context) {
	return null;
}

LmkAst* lmk_parser_parseClassFunction(LmkParser* this, LmkAst* context) {
	return null;
}
#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

static LmkAst* lmk_class_makeField(LmkParser* this, LmkAst* context, char* id, LmkString* typename) {
	// If this is undefined leave.
	if(is_undefined(context)) {
		return null;
	}

	// The field to create.
	LmkAst* classField = lmk_ast_init(AST_VariableDeclaration, context, 1, 1, context->source);
	classField->scope = ASTScope_Exclusive | ASTScope_Internal; // This is local to the function.
	classField->flags = ASTFlag_Final | ASTFlag_Locked; // This is fair too.
	classField->id = str_clone(id);
	classField->value.asValue->location = context->value.asClass->fields++;
	classField->symbolType = ASTSymbol_Field;

	// If this is a call to self...
	if(str_equals(typename, "Self")) {
		classField->value.asValue->typeClass = context;
	}

	// Then we good.
	else {
		classField->value.asValue->typeClass = lmk_parser_getClassDeclaration(this, context, typename);
	}

	classField->value.asValue->typename = lmk_str_cloneString(classField->value.asValue->typeClass->alias);
	lmk_parser_setAliasFromContext(this, context, classField);

	// Return the field.
	return classField;
}

static LmkAst* lmk_parser_parseConstructor(LmkParser* this, LmkAst* context) {
	// First, eat the `Self` token.
	LmkToken* token = lmk_parser_eat(this, TokenSelf, "the `Self` token to start the declaration of a constructor");

	//* Next, declare the AST.
	LmkAst* ast = lmk_ast_init(AST_FunctionDeclaration, context, token->line, token->column, context->source);
	LmkFunction* function = ast->value.asFunction; //? Extract this to make life easier for us.

	//* The return type of the function is the class it is inside of.
	function->returnType = context;
	function->type = ValueType_Concrete;
	function->typename = context->alias;

	//* The ID of this AST is the same one as that of its context.
	function->tag = lmk_str_cloneString(context->value.asClass->tag);
	ast->id = lmk_str_cloneString(function->tag);
	ast->flags |= ASTFlag_Static;
	ast->symbolType = ASTSymbol_Constructor; // This is a constructor.

	//? If the context has a generic template.
	if(is_not_undefined(context->value.asClass->template)) {
		//* The template of the constructor function is the same one of its class. 
		function->template = context->value.asClass->template;

		//* Push this information to the ID of this function.
		lmk_str_pushString(ast->id, context->value.asClass->template->value);
	}

	//* Next, to the signature, we push the opening parenthesis.
	lmk_str_push_char(ast->id, '(');

	//! Eat the left parenthesis.
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the parameter list of this constructor");
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	LmkAst* thisRef = lmk_ast_init(AST_VariableDeclaration, ast, token->line, token->column, context->source);
	thisRef->scope = ASTScope_Local; // This is local to the function.
	thisRef->flags |= ASTFlag_Mutable;
	thisRef->id = str_clone("this");
	thisRef->value.asValue->location = function->locals++; // Do not forget to set this up.
	thisRef->value.asValue->type = ValueType_Concrete; // Do not forget to set this up.
	thisRef->value.asValue->typeClass = context; // Do not forget to set this up.
	thisRef->value.asValue->typename = lmk_str_cloneString(context->alias); // Do not forget to set this up.
	
	// Set the alias of this variable.
	lmk_parser_setAliasFromContext(this, ast, thisRef);

	// This is fine too.
	lmk_ast_addChild(ast, thisRef); // Push this up to it.

	// While this is not at end.
	while(token->type != TokenRParen) {
		LmkAst* param = lmk_ast_init(AST_VariableDeclaration, ast, token->line, token->column, context->source);
		param->id = token->value;

		// After that, eat a colon.
		lmk_parser_eat(this, TokenColon, "a colon that would have been before the type of this parameter");

		// Now, it is time to enter the round of types.
		token = lmk_parser_peek(this, 0);

		//? If this was declared nullable...
		if(token->type == TokenQuestionMark) {
			param->flags |= ASTFlag_Nullable;

			// Eat the mutable token
			lmk_parser_eat(this, TokenQuestionMark, "???");

			// Advance.
			token = lmk_parser_peek(this, 0);
		}

		// if this token is the mut keyword.
		if(token->type == TokenMutable) {
			// Push the mutable keyword and one space to the identifier.
			lmk_str_push(ast->id, "mut ");

			// Eat the mutable token
			lmk_parser_eat(this, TokenMutable, "???");

			// Make the parameter mutable.
			param->flags |= ASTFlag_Mutable;
		}

		// If the next token is a primitive type.
		LmkAst* typeData = lmk_parser_parseTypeIdentifier(this, context);
		param->value.asValue->typename = typeData->alias;
		param->value.asValue->typeClass = typeData;

		// Append the right type to the uniqueID.
		lmk_str_pushString(ast->id, typeData->alias);

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// If we find a comma...
		if(token->type != TokenRParen) {
			// Push the comma too.
			lmk_str_push(ast->id, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.\n");
		}

		// When we are done with anything we need to be doing... just do this.
		token = lmk_parser_peek(this, 0);
		lmk_vec_push(function->params, param);
	}

	//* Finally, push the closing parenthesis.
	lmk_str_push_char(ast->id, ')');
	lmk_parser_eat(this, TokenRParen, "a closing parenthesis ')' to mark the end of the parameters of this function");

	//? Moving forward, if this had templates.
	if(is_not_undefined(function->template)) {
		// Replace the template this constructor came with
		lmk_str_replace(function->tag, function->template->value, str_clone(""));
	}

	//* Set the alias of this constructor.
	lmk_parser_setAliasFromContext(this, context, ast);

	// Look forward to the next token.
	token = lmk_parser_peek(this, 0);

	//? If this is an arrow.
	if(token->type == TokenArrow) {
		// Eat the arrow token
		token = lmk_parser_eat(this, TokenArrow, "??? Could not eat the Arrow Token in Constructor Declaration ???");

		// Create a return expression since it is just syntactic sugar for a return statement.
		LmkAst* result = lmk_parser_parseExpressionUnit(this, context);
		LmkString* resultType = null;

		// What we tie into it.
		LmkAst* returnExpr;

		//! If this is not undefined and the expression is a function...
		if(is_not_undefined(result)) {
			if(result->type == AST_Identifier) {
				resultType = result->value.tagged->value.asValue->typename;
			}

			// If this is a literal.
			else if(result->symbolType == ASTSymbol_Literal) {
				resultType = result->value.asValue->typename;
			}

			else if(result->type == AST_FunctionCall) {
				resultType = result->value.asFunctionCall->typename;
			}

			else {
				printf("Cause: %d\n", result->type);
				__lmkPrintError(this->file, "Unexpected result type for an inline constructor.", result->line, result->column, true);
			}

			// This is fair enough.
			returnExpr = lmk_parser_makeDirectiveStatement(this, ast, ASTDirective_Return, result, null);
		}

		// This if fair.
		else {
			returnExpr = result;
		}

		// If the value you find there somehow is not what we expected...
		if(!lmk_str_equals(resultType, context->alias)) {
			char buffer[2048];
			sprintf(buffer, "Unexpected type '%s' for the right hand side of a lambda constructor. Expected '%s'.", lmk_str_toCString(resultType), lmk_str_toCString(context->alias));
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		// This is fair enough.
		lmk_ast_addChild(ast, returnExpr);
	}

	else if(token->type == TokenSemicolon) {
		lmk_parser_eat(this, TokenSemicolon, "????");
	}

	else {
		// Eat the opening
		lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this constructor");

		// After eating the left brace... shift the token to the next one.
		token = lmk_parser_peek(this,  0);

		// While this is not a closing brace...
		while(token->type != TokenRBrace) {
			// Parse the statement in the constructor and then add it to the body of the constructor as a child.
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast));

			// There might be a need for this so move the token forward by 1 context.
			token = lmk_parser_peek(this,  0);
		}

		// Eat the closing brace after we are done.
		lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this constructor");
	}

	// This is fair enough.
	LmkAst* returnThis = lmk_parser_makeDirectiveStatement(this, ast, ASTDirective_Return, lmk_parser_buildIdentifierFor(this, context, thisRef), null);
	lmk_ast_addChild(ast, returnThis);

	// Return the constructor.
	return ast;
}

static LmkAst* lmk_parser_parseFieldDeclaration(LmkParser* this, LmkAst* context) {
	// Now, for the next token in the token stream...
	LmkToken* token = lmk_parser_peek(this, 0);

	// This is a variable declaration.
	LmkAst* ast = lmk_ast_init(AST_VariableDeclaration, context, token->line, token->column, context->source);

	// Just to catch whatever comes next.
	token = lmk_parser_peek(this, 0);

	// If the next token is a final modifier...
	if(token->type == TokenFinal) {
		lmk_parser_eat(this, TokenFinal, "ERROR in lmk_parser_parseFieldDeclaration(LmkParser *, LmkAst *). Failed to eat the `final` token.");
		ast->flags |= ASTFlag_Final; // This is now final.
		token = lmk_parser_peek(this, 0); // Fair enough.
	}

	if(token->type == TokenMutable) {
		lmk_parser_eat(this, TokenMutable, "ERROR in lmk_parser_parseFieldDeclaration(LmkParser *, LmkAst *). Failed to eat the `mut` token.");
		ast->flags |= ASTFlag_Mutable; // This is now final.
	}

	// Yeah, locate and assign this.
	token = lmk_parser_eat(this, TokenIdentifier, "an identifier to accompany this field declaration");
	
	// Fair enough.
	ast->id = token->value; // Yeah, this is fair enough as our identifier.

	// First, eat the colon token.
	lmk_parser_eat(this, TokenColon, "a colon before the type of this field");

	// Parse the identifier of this type.
	token = lmk_parser_peek(this, 0); // Look at what comes next.

	//? If this was declared nullable...
	if(token->type == TokenQuestionMark) {
		ast->flags |= ASTFlag_Nullable;

		// Eat the mutable token
		lmk_parser_eat(this, TokenQuestionMark, "???");

		// Advance.
		token = lmk_parser_peek(this, 0);
	}

	// Now go ahead to parse its type.
	LmkAst* type = lmk_parser_parseTypeIdentifier(this, context);

	if(is_undefined(type)) {
		char buffer[1024];
		snprintf(buffer, 1024, "There name '%s' does not denote any type declared at this scope.", token->value->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
		return null;
	}

	// Set the alias of this field.
	lmk_parser_setAliasFromContext(this, context, ast);

	// Assign the data type, typename, operator, and type class to the abstract syntax tree.
	ast->value.asValue->typename = type->alias;
	ast->value.asValue->type = ValueType_Concrete;
	ast->value.asValue->typeClass = type;
	ast->symbolType = ASTSymbol_Field;

	// Add the ID of this field to the symbol table.
	lmk_table_insert(__compiler->symbolTable, ast->id, TypeString, (LmkMapValue) {.as_ref = ast->id});

	// Now, you can return the abstract syntax tree.
	lmk_parser_parseEndOfStatement(this);
	return ast;
}

boolean lmk_parser_classImplements(LmkAst* class, LmkString* alias) {
	// If this is even a class at all...
	if(class->resolvedType == AST_ClassDeclaration) {
		LmkAst* base = lmk_vec_next(class->value.asClass->dependencies);

		while(is_not_undefined(base)) {
			//? If we find this base in our repo of dependencies...
			if(lmk_str_equals(base->alias, alias)) {
				return true; // Scream for joy.
			}

			// Move forward.
			base = lmk_vec_next(class->value.asClass->dependencies);
		}
	}



	return false;
}

void lmk_parser_addDependencyToClass(LmkParser* this, LmkAst* class, LmkAst* base) {
	//? If this is not yet defined...
	if(is_undefined(class->value.asClass->dependencies)) {
		class->value.asClass->dependencies = lmk_vec_init(TypePointer); // Initialize it.
	}

	// Push this to the list of dependencies for this class.
	lmk_vec_push(class->value.asClass->dependencies, base);
}

static inline
LmkModifiers lmk_parser_eatModifiers(LmkParser* this) {
	LmkToken* token = lmk_parser_peek(this, 0);
	uint32_t flags = 0;
	uint32_t scope = 0;

	// Eat this guy right up.
	forever {
		// First, check out namespace level access-level specifiers
		if(token->type == TokenScopeNamespace) {
			// If the scope has already been set.
			if(scope & ASTScope_Internal || scope & ASTScope_Declared) {
				__lmkPrintError(this->file, "Duplicate use of access level modifier at the namespace context.", token->line, token->column, true);
			}

			// Since we have not found anything yet...
			if(str_equals(token->value, "internal")) {
				scope |= ASTScope_Internal;
			}

			else {
				scope |= ASTScope_Declared;
			}
		}

		// If this is the unsafe tokens.
		else if(token->type == TokenUnsafe) {
			if(flags & ASTFlag_Unsafe) {
				__lmkPrintError(this->file, "As convenient as an unsafe unsafe symbol would sound, well, it does not exist... yet. 👀", token->line, token->column, true);
			}

			flags |= ASTFlag_Unsafe;
		}

		// If this is the foreign token.
		else if(token->type == TokenExternal) {
			if(flags & ASTFlag_External) {
				__lmkPrintError(this->file, "As convenient as an foreign foreign symbol would sound, well, it does not exist... yet. 👀", token->line, token->column, true);
			}

			flags |= ASTFlag_External;
		}

		else if(token->type == TokenScopeClass) {
			if(scope & ASTScope_Exclusive || scope & ASTScope_Classified || scope & ASTScope_Public) {
				__lmkPrintError(this->file, "Duplicate use of access level modifier at the type context.", token->line, token->column, true);
			}

			if(str_equals(token->value, "public")) {
				scope |= ASTScope_Public;
			}

			else if(str_equals(token->value, "exclusive")) {
				scope |= ASTScope_Exclusive;
			}

			else {
				scope |= ASTScope_Classified;
			}
		}

		// Destroy the loop
		else {
			// End the loop.
			break;
		}

		//* If you made it this far, eat the token.
		lmk_parser_eat(this, token->type, "???");
		token = lmk_parser_peek(this, 0);
	}

	//? If this had no class-level access specifiers.
	if(!(scope & ASTScope_Exclusive || scope & ASTScope_Classified || scope & ASTScope_Public)) {
		scope |= ASTScope_Exclusive;
	}

	//* Return the modifiers.
	return (LmkModifiers) {
		.flags = flags,
		.scope = scope,
	};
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
		return null;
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
	LmkModifiers modifiers = lmk_parser_eatModifiers(this);
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = null;

	if(token->type == TokenSelf) {
		ast = lmk_parser_parseConstructor(this, context);
	}

	else if(token->type == TokenIdentifier) {
		ast = lmk_parser_parseFieldDeclaration(this, context);
	}

	else if(token->type == TokenAnnotation) {
		Vec(LmkAst*)* attributes = lmk_parser_parseAttributeReference(this, context);
		ast = lmk_parser_parseClassBody(this, context);
		ast->attributes = attributes;
	}

	else {
		ast = lmk_parser_parseFunctionDeclaration(this, context);
		ast->symbolType = ASTSymbol_ClassFunction;
	}

	// Now, add the necessary information.
	ast->flags |= modifiers.flags;
	ast->scope |= modifiers.scope;

	return ast;
}

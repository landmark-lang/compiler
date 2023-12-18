#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>
#include <lmc/optimize.h>

static LmkAst* lmk_parser_parseConstructor(LmkParser* this, LmkAst* context, LmkAst* class) {
	// First, eat the `Self` token.
	LmkToken* token = lmk_parser_eat(this, TokenSelf, "the `Self` token to start the declaration of a constructor");

	//* Next, declare the AST.
	LmkAst* ast = lmk_ast_init(AST_FunctionDeclaration, class, context, token->line, token->column);
	LmkFunction* function = ast->value.asFunction; //? Extract this to make life easier for us.

	//* The return type of the function is the class it is inside of.
	function->returnType = class;
	function->type = ValueType_Concrete;
	function->typename = lmk_str_cloneString(class->alias);

	//* The ID of this AST is the same one as that of its context.
	function->tag = lmk_str_cloneString(class->value.asClass->tag);

	//* We give the constructor a very different name so that it does not clash with the declaration of its class.
	ast->id = lmk_str_init("$ctor_", true);
	lmk_str_pushString(ast->id, function->tag);

	// Append the right flags.
	ast->flags |= ASTFlag_Static;
	ast->symbolType = ASTSymbol_Constructor; // This is a constructor.

	//? If the context has a generic template.
	if(is_not_undefined(class->value.asClass->template)) {
		//* The template of the constructor function is the same one of its class. 
		function->template = class->value.asClass->template;
	}

	//* Next, to the signature, we push the opening parenthesis.
	lmk_str_push_char(function->signature, '(');

	//! Eat the left parenthesis.
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the parameter list of this constructor");
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	LmkAst* thisRef = lmk_ast_init(AST_VariableDeclaration, ast, context, token->line, token->column);
	thisRef->scope = ASTScope_Local; // This is local to the function.
	thisRef->flags |= ASTFlag_Mutable;
	thisRef->id = str_clone("this");
	thisRef->value.asValue->location = function->locals++; // Do not forget to set this up.
	thisRef->value.asValue->type = ValueType_Concrete; // Do not forget to set this up.
	thisRef->value.asValue->typeClass = class; // Do not forget to set this up.
	thisRef->value.asValue->typename = lmk_str_cloneString(class->alias); // Do not forget to set this up.
	
	// Set the alias of this variable.
	lmk_parser_setAliasFromContext(this, ast, thisRef);

	// This is fine too.
	lmk_vec_push(function->params, thisRef);

	// While this is not at end.
	while(token->type != TokenRParen) {
		// Eat the parameter identifier.
		token = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of this parameter");

		// Make the parameter.
		LmkAst* param = lmk_ast_init(AST_VariableDeclaration, ast, context, token->line, token->column);
		param->id = token->value;

		// After that, eat a colon.
		lmk_parser_eat(this, TokenColon, "a colon that would have been before the type of this parameter");

		// Now, it is time to enter the round of types.
		token = lmk_parser_peek(this, 0);

		// if this token is the mut keyword.
		if(token->type == TokenMutable) {
			// Push the mutable keyword and one space to the identifier.
			lmk_str_push(function->signature, "mut ");

			// Eat the mutable token
			lmk_parser_eat(this, TokenMutable, "???");

			// Make the parameter mutable.
			param->flags |= ASTFlag_Mutable;
		}

		// If the next token is a primitive type.
		LmkAst* typeData = lmk_parser_parseTypeIdentifier(this, context, class);
		param->value.asValue->typename = typeData->alias;
		param->value.asValue->typeClass = typeData;

		if(typeData->type == AST_GenericType) {
			param->value.asValue->type = ValueType_Template;
		}

		else if(typeData->type == AST_TupleType) {
			param->value.asValue->type = ValueType_Tuple;
		}

		else if(typeData->type == AST_FunctionalType) {
			param->value.asValue->type = ValueType_Functional;
		}

		else {
			param->value.asValue->type = ValueType_Concrete;
		}


		// Append the right type to the uniqueID.
		lmk_str_pushString(function->signature, typeData->alias);

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// If we find a comma...
		if(token->type != TokenRParen) {
			// Push the comma too.
			lmk_str_push(function->signature, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.\n");
		}

		// When we are done with anything we need to be doing... just do this.
		token = lmk_parser_peek(this, 0);
		lmk_vec_push(function->params, param);
	}

	//* Finally, push the closing parenthesis.
	lmk_str_push_char(function->signature, ')');
	lmk_parser_eat(this, TokenRParen, "a closing parenthesis ')' to mark the end of the parameters of this function");

	//? Moving forward, if this had templates.
	if(is_not_undefined(function->template)) {
		// Replace the template this constructor came with
		lmk_str_replace(function->tag, function->template->value, str_clone(""));
	}

	//* Set the alias of this constructor.
	lmk_parser_setAliasFromContext(this, class, ast);

	// Look forward to the next token.
	token = lmk_parser_peek(this, 0);

	//? If this is an arrow.
	if(token->type == TokenArrow) {
		// Eat the arrow token
		token = lmk_parser_eat(this, TokenArrow, "??? Could not eat the Arrow Token in Constructor Declaration ???");

		// Create a return expression since it is just syntactic sugar for a return statement.
		LmkAst* result = lmk_parser_parseExpression(this, context, class);

		//! If this is not undefined and the expression is a function...
		if(is_undefined(result)) {
			__lmkPrintError(this->file, "Unable to generate the return expression from an arrow constructor.", token->line, token->column, true);
		}

		// This is fair enough.
		LmkAst* returnExpr = lmk_parser_makeDirectiveStatement(this, ast, ASTDirective_Return, result, null);

		// This is fair enough.
		lmk_ast_addChild(ast, returnExpr);

		// Eat this one out.
		lmk_parser_eat(this, TokenSemicolon, "????");
	}

	else if(token->type == TokenSemicolon) {
		lmk_parser_eat(this, TokenSemicolon, "????");

		// This is fair enough.
		LmkAst* returnExpr = lmk_parser_makeDirectiveStatement(this, ast, ASTDirective_Return, lmk_parser_buildIdentifierFor(this, context, thisRef), null);

		// This is fair enough.
		lmk_ast_addChild(ast, returnExpr);
	}

	else {
		// Eat the opening
		lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this constructor");

		// After eating the left brace... shift the token to the next one.
		token = lmk_parser_peek(this,  0);

		// While this is not a closing brace...
		while(token->type != TokenRBrace) {
			// Parse the statement in the constructor and then add it to the body of the constructor as a child.
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));

			// There might be a need for this so move the token forward by 1 context.
			token = lmk_parser_peek(this,  0);
		}

		// Eat the closing brace after we are done.
		lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this constructor");;

		// This is fair enough.
		LmkAst* returnExpr = lmk_parser_makeDirectiveStatement(this, ast, ASTDirective_Return, lmk_parser_buildIdentifierFor(this, context, thisRef), null);

		// This is fair enough.
		lmk_ast_addChild(ast, returnExpr);
	}

	// Return the constructor.
	return ast;
}

static LmkAst* lmk_parser_parseFieldDeclaration(LmkParser* this, LmkAst* context, LmkAst* class) {
	// Now, for the next token in the token stream...
	LmkToken* token = lmk_parser_peek(this, 0);

	//? If this should never have any fields.
	if(lmk_isNumberType(class) || str_equals_any(class->id, (char*[]){"any", "boolean", "fn", "tuple", "ByteArray", "Ref"}, 6)) {	
		char buffer[512];
		snprintf(buffer, 512, "The classs '%s' is not allowed to have any fields. If you need fields for this, consider creating a wrapper class with one of the fields being an instance of '%s'.", lmk_str_toCString(class->alias), lmk_str_toCString(class->alias));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// This is a variable declaration.
	LmkAst* ast = lmk_ast_init(AST_VariableDeclaration, class, context, token->line, token->column);

	// Yeah, locate and assign this.
	token = lmk_parser_eat(this, TokenIdentifier, "an identifier to accompany this field declaration");
	
	// Fair enough.
	ast->id = token->value; // Yeah, this is fair enough as our identifier.

	// First, eat the colon token.
	lmk_parser_eat(this, TokenColon, "a colon before the type of this field");

	// Parse the identifier of this type.
	token = lmk_parser_peek(this, 0); // Look at what comes next.

	// Now go ahead to parse its type.
	LmkAst* type = lmk_parser_parseTypeIdentifier(this, context, class);

	if(is_undefined(type)) {
		char buffer[512];
		snprintf(buffer, 512, "There name '%s' does not denote any type declared at this scope.", token->value->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
		return null;
	}

	// Set the alias of this field.
	lmk_parser_setAliasFromContext(this, class, ast);

	// Assign the data type, typename, operator, and type class to the abstract syntax tree.
	ast->value.asValue->typename = type->alias;
	ast->value.asValue->type = ValueType_Concrete;
	ast->value.asValue->typeClass = type;
	ast->symbolType = ASTSymbol_Field;

	// Now, you can return the abstract syntax tree.
	lmk_parser_parseEndOfStatement(this);
	return ast;
}

boolean lmk_parser_classImplements(LmkAst* class, LmkString* alias) {
	// If this is even a class at all...
	if(class->type == AST_ClassDeclaration && is_not_undefined(class->value.asClass->dependencies)) {
		int old = class->value.asClass->dependencies->cursor;
		class->value.asClass->dependencies->cursor = 0;

		// Check each base.
		LmkAst* base = lmk_vec_next(class->value.asClass->dependencies);

		while(is_not_undefined(base)) {
			//? If we find this base in our repo of dependencies...
			if(lmk_str_equals(base->alias, alias)) {
				// Reset this cursor.
				class->value.asClass->dependencies->cursor = old;
				return true; // Scream for joy.
			}

			// Move forward.
			base = lmk_vec_next(class->value.asClass->dependencies);
		}

		class->value.asClass->dependencies->cursor = old;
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

	// Initialize the AST.
	LmkAst* ast = lmk_ast_init(AST_ClassDeclaration, context, context, token->line, token->column);
	ast->id = lmk_str_cloneString(token->value);
	lmk_parser_setAliasFromContext(this, context, ast); // Set the alias of this class.

	// Now... let us check this identifier to see if it is a reserved word and this declaration was not made inside the base namespace.
	if(!lmk_ast_isValidId(ast->id)) {
		if(!lmk_str_equals(context->alias, lmk_ast_expectedLocation(ast->id))) {
			char buffer[512];
			snprintf(buffer, 512, "Illegal identifier. The identifier '%s' is reserved for a Landmark type and is not allowed for use by a user-level app or library.", token->value->raw);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
			return null;
		}

		// Since this is kind of valid...
		ast->flags |= ASTFlag_Native; // This is now native.

		//? Make this a reference.
		if(str_equals_any(ast->id, (char*[]) { "any", "Ref", "ByteArray" }, 3)) {
			ast->flags |= ASTFlag_Reference;
		}
	}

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
			LmkAst* statement = lmk_parser_parseClassBody(this, context, ast); // First, parse this statement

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

LmkAst* lmk_parser_parseClassBody(LmkParser* this, LmkAst* context, LmkAst* class) {
	LmkModifiers modifiers = lmk_parser_eatModifiers(this);
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = null;

	if(token->type == TokenSelf) {
		ast = lmk_parser_parseConstructor(this, context, class);
	}

	else if(token->type == TokenIdentifier) {
		ast = lmk_parser_parseFieldDeclaration(this, context, class);
	}

	else if(token->type == TokenAnnotation) {
		Vec(LmkAst*)* attributes = lmk_parser_parseAttributeReference(this, context);
		ast = lmk_parser_parseClassBody(this, context, class);
		ast->attributes = attributes;
	}

	else {
		ast = lmk_parser_parseFunctionDeclaration(this, context, class);
		ast->symbolType = ASTSymbol_ClassFunction;
	}

	// Now, add the necessary information.
	ast->flags |= modifiers.flags;
	ast->scope |= modifiers.scope;

	return ast;
}

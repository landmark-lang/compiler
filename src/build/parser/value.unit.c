#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

LmkAst* lmk_parser_parseObjectReference(LmkParser* this, LmkAst* context, LmkAst* lhs) {
	LmkToken* token = lmk_parser_peek(this, 0);

	//? If this is not an object reference... you can go back now.
	if(is_undefined(lhs) || token->type != TokenDotClass) {
		return lhs;
	}

	// For now just return null
	return lhs;
}

LmkAst* lmk_parser_parseStaticReference(LmkParser* this, LmkAst* context, LmkAst* lhs) {
	LmkToken* token = lmk_parser_peek(this, 0);

	//? If this is not an object reference... you can go back now.
	if(is_undefined(lhs) || token->type != TokenStaticReference) {
		return lhs;
	}

	// For now just return null
	return lhs;
}

LmkAst* lmk_parser_parseExpressionUnit(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = null;

	if(token->type == TokenLiteralBoolean) {
		// First, eat the boolean literal.
		lmk_parser_eat(this, TokenLiteralBoolean, "a boolean literal. Internal error at " __FILE__);

		// Move along.
		ast = lmk_ast_init(AST_BooleanLiteral, context, token->line, token->column, context->source);
		LmkVariable* var = ast->value.asValue;

		// The alias of this literal is its value.
		ast->alias = token->value;

		// Assign the properties of the value type.
		var->type = ValueType_Concrete;
		var->typeClass = lmk_parser_getClassDeclaration(this, context, str_clone("boolean"));
		var->typename = var->typeClass->alias;
	}

	else if(token->type == TokenLiteralInt) {
		// First, eat the boolean literal.
		lmk_parser_eat(this, TokenLiteralInt, "an integer literal. Internal error at " __FILE__);

		// Move along.
		ast = lmk_ast_init(AST_IntLiteral, context, token->line, token->column, context->source);
		LmkVariable* var = ast->value.asValue;

		// The alias of this literal is its value.
		ast->alias = token->value;

		// Assign the properties of the value type.
		var->type = ValueType_Concrete;
		var->typeClass = lmk_parser_getClassDeclaration(this, context, str_clone("int"));
		var->typename = var->typeClass->alias;
	}

	else if(token->type == TokenLiteralFloat) {
		// First, eat the boolean literal.
		lmk_parser_eat(this, TokenLiteralFloat, "an integer literal. Internal error at " __FILE__);

		// Move along.
		ast = lmk_ast_init(AST_FloatLiteral, context, token->line, token->column, context->source);
		LmkVariable* var = ast->value.asValue;

		// The alias of this literal is its value.
		ast->alias = token->value;

		// Assign the properties of the value type.
		var->type = ValueType_Concrete;
		var->typeClass = lmk_parser_getClassDeclaration(this, context, str_clone("float"));
		var->typename = var->typeClass->alias;
	}

	else if(token->type == TokenLiteralNull) {
		// First, eat the boolean literal.
		lmk_parser_eat(this, TokenLiteralNull, "an integer literal. Internal error at " __FILE__);

		// Move along.
		ast = lmk_ast_init(AST_NullLiteral, context, token->line, token->column, context->source);
		LmkVariable* var = ast->value.asValue;

		// The alias of this literal is its value.
		ast->alias = token->value;

		// Assign the properties of the value type.
		var->type = ValueType_Concrete;
		var->typeClass = lmk_parser_getClassDeclaration(this, context, str_clone("Nullable"));
		var->typename = var->typeClass->alias;
	}

	else if(token->type == TokenLiteralString) {
		// First, eat the boolean literal.
		lmk_parser_eat(this, TokenLiteralString, "an integer literal. Internal error at " __FILE__);

		// Move along.
		ast = lmk_ast_init(AST_StringLiteral, context, token->line, token->column, context->source);
		LmkVariable* var = ast->value.asValue;

		// The alias of this literal is its value.
		ast->alias = token->value;

		// Assign the properties of the value type.
		var->type = ValueType_Concrete;
		var->typeClass = lmk_parser_getClassDeclaration(this, context, str_clone("string"));
		var->typename = var->typeClass->alias;
	}

	else if(token->type == TokenThis) {
		// First, eat the this token.
		lmk_parser_eat(this, TokenThis, "the 'this' token to signify a reference to the object at this scope");

		// Get the reference to the THIS object.
		LmkAst* thisRef = lmk_ast_getChild(context, str_clone("this"), true);

		// If you do not find it.
		if(is_undefined(thisRef)) {
			__lmkPrintError(this->file, "Found usage of the 'this' keyword outside of an instance class, method, or function.", token->line, token->column, true);
		}

		// Build an identifier for this and return it.
		ast = lmk_parser_buildIdentifierFor(this, context, thisRef);
	}

	else if(token->type == TokenAsync || token->type == TokenFunction) {
		return lmk_parser_parseFunctionAsValue(this, context);
	}

	else if(token->type == TokenSuper) {
		// Eat this token.
		token = lmk_parser_eat(this, TokenSuper, "the 'Base' token while parsing an expression unit");

		// Get the class this statement lives inside of.
		LmkAst* class = lmk_parser_getParentClass(this, context);

		//? If there is no such class...
		if(is_undefined(class) || class->type != AST_ClassDeclaration || is_undefined(class->value.asClass->base)) {
			char buffer[1024];
			snprintf(buffer, 1024, "The 'Base' keyword is only valid when used inside a base implementation body.");
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		// This AST has to be a structural reference of sorts.
		ast = lmk_parser_parseStaticReference(this, context, class->value.asClass->base);
	}

	else if(token->type == TokenSelf) {
		// Let's check what is ahead.
		LmkToken* ahead = lmk_parser_peek(this, 1);

		// If this is a constructor...
		if(ahead->type == TokenLParen) {
			ast = lmk_parser_parseFunctionCall(this, context);
		}

		else {
			// Eat this token.
			token = lmk_parser_eat(this, TokenSelf, "the 'Self' token while parsing an expression unit");

			// Get the class.
			LmkAst* class = lmk_parser_getParentClass(this, context);

			// If this is not defined.
			if(is_undefined(class)) {
				char buffer[1024];
				snprintf(buffer, 1024, "The 'Self' keyword is only valid when used inside a class or base body.");
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// This AST has to be a structural reference of sorts.
			ast = lmk_parser_parseStaticReference(this, context, class);
		}
	}

	else if(token->type == TokenLParen) {
		//! Eat the left parenthesis.
		lmk_parser_eat(this, TokenLParen, "an opening parenthesis '(' to mark the start of this grouped expression.");

		//* This is what we give back.
		ast = lmk_parser_parseExpression(this, context); // The left hand side should typically be an expression parse away.
		
		//! Eat the closing right parenthesis.
		lmk_parser_eat(this, TokenRParen, "a closing parenthesis ')' to mark the end of this grouped expression.");
	}

	else if(token->type == TokenIdentifier) {
		// Look ahead to find this one.
		LmkToken* ahead = lmk_parser_peek(this, 1);

		//? If this is a generic function or a constructor for a generic type....
		if(ahead->type == TokenLesser || ahead->type == TokenLParen) {
			return lmk_parser_parseFunctionCall(this, context);
		}

		else if(ahead->type == TokenStaticReference) {
			// Fair enough.
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of a static context");

			// The left hand side of things.
			LmkAst* lhs = lmk_parser_getSymbol(this, context, token->value);

			// If we could not find it.
			if(is_undefined(lhs)) {
				char buffer[1024];
				snprintf(buffer, 1024, "The identifier '%s' does not denote any symbol declared at this scope", token->value->raw);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// Push it forward while kicking it in overdrive.
			ast = lmk_parser_parseStaticReference(this, context, lhs);
		}

		else {
			// Eat this identifier.
			lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of a variable");

			// This is fair enough too.
			LmkAst* var = lmk_parser_getSymbol(this, context, token->value);

			// If this has not been declared at this scope. 
			if(is_undefined(var)) {
				char buffer[1024];
				snprintf(buffer, 1024, "The identifier '%s' does not denote any variable or class property declared at this scope. All class properties and variables must be declared before their usage. We do not have variable... hoisting.", token->value->raw);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// Since we found the variable...
			ast = lmk_parser_buildIdentifierFor(this, context, var);
		}
	}

	else {
		char buffer[1024];
		snprintf(buffer, 1024, "The token '%s' is not allowed in an expression.", token->value->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Return this but parse all the object references associated with it.
	return lmk_parser_parseObjectReference(this, context, ast);
}

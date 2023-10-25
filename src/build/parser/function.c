#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>

static inline LmkAst* lmk_parser_parseFunctionType(LmkParser* this, LmkAst* function, LmkAst* type) {
	// TODO: Later on, actually return something different depending on if the function is an async, async*, or async**
	return type;
}

LmkAst* lmk_parser_parseFunctionDeclaration(LmkParser* this, LmkAst* context) {
	int flags = 0;
	LmkToken* token = lmk_parser_peek(this, 0); //  Look ahead

	// This is the first one.
	if(token->type == TokenAsync) {
		lmk_parser_eat(this, TokenAsync, "the 'async' keyword while parsing a function declaration");
		token = lmk_parser_peek(this, 0);

		// Let's check out what comes next.
		if(token->type == TokenMultiply) {
			lmk_parser_eat(this, TokenMultiply, "the '*' token while parsing an async function declaration.");
			flags |= ASTFlag_AsyncVoid;
		}

		else if(token->type == TokenPow) {
			lmk_parser_eat(this, TokenMultiply, "the '**' token while parsing an async function declaration.");
			flags |= ASTFlag_AsyncStream;
		}

		else {
			flags |= ASTFlag_Async;
		}
	}

	// Let's eat the function keyword next.
	lmk_parser_eat(this, TokenFunction, "the 'fn' keyword to start the declaration of a function");

	// Eat the identifier.
	token = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of the function being declared.");

	// Create the AST of this function.
	LmkAst* ast = lmk_ast_init(AST_FunctionDeclaration, context, token->line, token->column, context->source);
	ast->symbolType = ASTSymbol_Function;
	ast->id = lmk_str_cloneString(token->value);
	ast->value.asFunction->tag = lmk_str_cloneString(token->value); // The ID of this function is its tag.

	// The function inside of this object.
	LmkFunction* function = ast->value.asFunction;
	int index = 0; // The ith parameter which is probably where we really are right now.
	boolean foundObject = false;

	// Look ahead to check out what is next.
	token = lmk_parser_peek(this, 0);

	//? If this is a lesser than symbol (meaning this is a generic function.)
	if(token->type == TokenLesser) {
		// Parse the template declaration.
		function->template = lmk_parser_parseTemplateDeclaration(this, context);

		// Push this to the identifier of the function.
		lmk_str_pushString(ast->id, function->template->value);
	}

	//? After this, move forward.
	// Now push this.
	lmk_str_push_char(ast->id, '('); // Push the opening parenthesis to the ID of the function.
	lmk_str_push_char(function->signature, '('); // Push the opening parenthesis to the signature of the function.

	// Next, move forward by one token, again.
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the argument list of this function.");
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	// While this is not the end of the arguments list.
	while(token->type != TokenRParen) {
		// If we have found an instance reference...
		if(index == 0 && (token->type == TokenMutable || token->type == TokenThis)) {
			if(!(context->type == AST_BaseDeclaration || context->type == AST_EnumDeclaration || context->type == AST_ClassDeclaration)) {
				__lmkPrintError(this->file, "Found a class method that is not inside of a class or a base. This means that we found syntax that looks like 'this' or 'mut this' outside of a class method.", token->line, token->column, true);
			}

			// You found an object.
			foundObject = true;

			// Declare the AST for this parameter.
			LmkAst* param = lmk_ast_init(AST_VariableDeclaration, context, token->line, token->column, context->source);
			param->scope |= ASTScope_Local; // This is local to a function.
			param->flags |= ASTFlag_Final; // This is final, meaning that you cannot
			param->id = str_clone("this"); // The ID of this one, is `this`.
			param->value.asValue->typeClass = context;
			param->value.asValue->type = ValueType_Concrete;
			param->value.asValue->typename = context->alias; // Set this up properly.
			param->value.asValue->location = function->locals++; // Add this up.

			// Set the alias of this parameter.
			lmk_parser_setAliasFromContext(this, ast, param);

			//? If this was declared nullable...
			if(token->type == TokenQuestionMark) {
				param->flags |= ASTFlag_Nullable;

				// Eat the mutable token
				lmk_parser_eat(this, TokenQuestionMark, "???");

				// Advance.
				token = lmk_parser_peek(this, 0);
			}

			// If this all just happens to be fine...
			if(token->type == TokenMutable) {
				// Eat the mutable token
				lmk_parser_eat(this, TokenMutable, "???");

				// Make the parameter mutable.
				param->flags |= ASTFlag_Mutable;
			}

			// Eat the this keyword
			lmk_parser_eat(this, TokenThis, "the 'this' keyword to refer to the contextual instance of the class or base it resides in");
			token = lmk_parser_peek(this,  0); // GO to the top now.

			// Push this parameter to the list of function parameters.			
			lmk_vec_push(function->params, param); // Push this up to it.

			// If we find a comma...
			if(token->type != TokenRParen) {
				// Eat the comma
				lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.\n");
			}

			// Increase this by 1
			index++;
			continue;
		}

		//? Since we did not find the `this` pointer.
		LmkAst* param = lmk_ast_init(AST_VariableDeclaration, context, token->line, token->column, context->source);
		param->scope |= ASTScope_Local; // This is local to a function.
		param->flags |= ASTFlag_Final; // Function parameters are always final in the sense that they cannot actually be reassigned.

		//! Eat the identifier.
		token = lmk_parser_eat(this, TokenIdentifier, "a valid identifier that denotes the name of a function parameter");
		param->id = token->value; // The name of this parameter is the ID of the token you found.
		lmk_parser_setAliasFromContext(this, ast, param); // Set the alias.

		//! After that, eat the colon that hints at a type declaration.
		lmk_parser_eat(this, TokenColon, "a colon that would have been before the type of this parameter");

		// Look forward.
		token = lmk_parser_peek(this, 0);

		//? If this is the move token something else.
		if(token->type == TokenMove) {
			param->flags |= ASTFlag_Moved; // This moves you inward. Take note.

			// Eat the mutable token
			lmk_parser_eat(this, TokenMove, "???");

			// Advance.
			token = lmk_parser_peek(this, 0);
		}

		//? If this was declared nullable...
		if(token->type == TokenQuestionMark) {
			param->flags |= ASTFlag_Nullable;

			// Eat the mutable token
			lmk_parser_eat(this, TokenQuestionMark, "???");

			// Advance.
			token = lmk_parser_peek(this, 0);
		}

		//? If this is a mutable function parameter.
		if(token->type == TokenMutable) {
			// Eat the mutable symbol.
			lmk_parser_eat(this, TokenMutable, "the `mut` keyword while parsing a function parameter");

			// Push this string to the identifier and signatures of the function.
			lmk_str_push(ast->id, "mut ");
			lmk_str_push(function->signature, "mut ");

			//* Remember that this is a mutable parameter.
			param->flags |= ASTFlag_Mutable;

			// Move to what is next. 
			token = lmk_parser_peek(this, 0);
		}

		// Parse this type at the context of this AST. JUST in case this is a generic function.
		LmkAst* type = lmk_parser_parseTypeIdentifier(this, ast);

		// Fair enough.
		if(is_undefined(type)) {
			__lmkPrintError(this->file, "This symbol does not name a type.", token->line, token->column, true);
			return null;
		}

		//* Update the type information on this variable.
		param->value.asValue->typeClass = type;
		param->value.asValue->type = ValueType_Concrete;
		param->value.asValue->typename = type->alias; // Set this up properly.

		//* Update the index of this parameter inside the
		param->value.asValue->location = function->locals++;

		//* Next, push the data type of this parameter to the function's identifier and signature.
		lmk_str_pushString(ast->id, type->alias);
		lmk_str_pushString(function->signature, type->alias);

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		//? If we find a comma...
		if(token->type != TokenRParen) {
			// Push the comma too.
			lmk_str_push(ast->id, ", ");
			lmk_str_push(function->signature, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "a comma to separate the list of arguments in a function declaration\n");
		}

		// When we are done with anything we need to be doing... just do this.
		token = lmk_parser_peek(this, 0);
		lmk_vec_push(function->params, param); // Push this up to it.
		index++; // Increase this by 1.	
	}

	// Parse the closing identifiers.
	lmk_str_push_char(ast->id, ')');
	lmk_str_push_char(function->signature, ')');
	lmk_parser_setAliasFromContext(this, context, ast); // Set the alias of this symbol here.

	//! If this is beyond our breaking point...
	if(function->params->length > 255) {
		// A single function is allowed to have no more than 255 para
		__lmkPrintError(this->file, "A single function is only allowed to have up to 255 parameters (which is a pretty high upper limit).", token->line, token->column, true);
	}

	// Eat the closing parenthesis.
	lmk_parser_eat(this, TokenRParen, "a right parenthesis ')' to close up the list of parameters in the function");

	// Hmm-kay, we can keep going on.
	token = lmk_parser_peek(this, 0); // Look at what comes next.

	//? Is this a colon that signals for a type declaration?
	if(token->type == TokenColon) {
		lmk_parser_eat(this, TokenColon, "a colon to start the type declaration of a function.");

		LmkAst* type = lmk_parser_parseTypeIdentifier(this, ast);
		function->returnType = type;
		function->typename = type->alias;

		// This is fair.
		if(type->resolvedType == AST_TupleType) {
			function->type = ValueType_Tuple;
		}

		else if(type->resolvedType == AST_FunctionalType) {
			function->type = ValueType_Functional;
		}

		else if(type->resolvedType == AST_GenericType) {
			function->type = ValueType_Template;
		}

		else {
			function->type = ValueType_Concrete;
		}

		// Move forward.
		token = lmk_parser_peek(this, 0);
	}

	else {
		function->returnType = null;
		function->type = 500;
		function->typename = null;
	}

	if(!foundObject && (context->type == AST_BaseDeclaration || context->type == AST_EnumDeclaration || context->type == AST_ClassDeclaration)) {
		flags |= ASTFlag_Static;
	}

	// Set the flags to the right thing.
	ast->flags |= flags;

	// After that, it is time to parse the body of the function declaration.
	if(token->type == TokenLBrace) { // If this is an opening brace...
		// Eat the closing brace.
		lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this function");

		// After eating the left brace... shift the token to the next one.
		token = lmk_parser_peek(this,  0);

		// While this is not a closing brace...
		while(token->type != TokenRBrace) {
			// Parse the statement in the function and then add it to the body of the function as a child.
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast));

			// The end of a statement is gone.
			lmk_parser_parseEndOfStatement(this);

			// There might be a need for this so move the token forward by 1 context.
			token = lmk_parser_peek(this,  0);
		}

		// Eat the closing brace after we are done.
		lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this function");
	}

	else if(token->type == TokenSemicolon) {
		lmk_parser_parseEndOfStatement(this);
	}

	else {
		// Parse the statement in the function and then add it to the body of the function as a child.
		lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast));

		// The end of a statement is gone.
		lmk_parser_parseEndOfStatement(this);
	}

	// If this is still undefined...
	if(is_undefined(function->returnType)) {
		function->returnType = lmk_parser_getClassDeclaration(this, context, str_clone("fn"));
		function->typename = function->returnType->alias;
		function->type = ValueType_Concrete;
	}

	// Return this.
	return ast;
}

LmkAst* lmk_parser_parseFunctionalType(LmkParser* this, LmkAst* context) {
	// The first token is the function keyword.
	LmkToken* token = lmk_parser_eat(this, TokenFunction, "the 'fn' keyword to mark the start of this functional type.");

	// Eat the AST.
	LmkAst* ast = lmk_ast_init(AST_FunctionalType, context, token->line, token->column, context->source);
	LmkFunctionalType* fnType = ast->value.asFunctionalType; // Keep the functional type saved away.

	// At this point... it is time to begin parsing the functional type.
	lmk_parser_eat(this, TokenLParen, "the left parenthesis '(' that starts the list of arguments for this functional type");
	lmk_str_push_char(fnType->signature, '('); // Push the left parenthesis there.

	//* Look at the token that comes next.
	token = lmk_parser_peek(this, 0);

	//? While this is not the end of the argument list.
	while(token->type != TokenRParen) {
		// This is fine.
		if(token->type == TokenMutable) {
			// First, eat the mutable token.
			lmk_parser_eat(this, TokenMutable, "Failed to eat `mut` keyword in '" __FILE__ "'. Fix this.");

			// Next, is to add the mut keyword to the signature of the function.
			lmk_str_push(fnType->signature, "mut ");
		}

		// Initialize the AST of the function parameter.
		LmkAst* param = lmk_parser_parseTypeIdentifier(this, context);

		// We append this lad.
		lmk_str_pushString(fnType->signature, param->alias);

		// Look at what comes next.
		token = lmk_parser_peek(this, 0);

		// If what comes next is not the closing parenthesis.
		if(token->type != TokenRParen) {
			//! Eat what we expect to be a comma.
			lmk_parser_eat(this, TokenComma, "a comma ',' to separate the list of arguments inside of this functional type");
			
			// Append the comma to our signature.
			lmk_str_push(fnType->signature, ", ");

			// Look forward once more.
			token = lmk_parser_peek(this, 0);
		}
	}

	// Eat the closing parenthesis.
	lmk_parser_eat(this, TokenRParen, "the right parenthesis ')' that ends the list of arguments for this functional type");

	// Push the closing parenthesis.
	lmk_str_push_char(fnType->signature, ')'); // Push the closing parenthesis here.
	ast->alias = fnType->signature; // The alias of this functional type IS its signature.

	//* Insert this type to the type table
	lmk_table_insert(__compiler->typeData, ast->alias, TypeInt, (LmkMapValue) {.as_int = __compiler->types++});

	// Return this AST
	return ast;
}

LmkAst* lmk_parser_parseStatementInFunction(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = null;

	if(token->type == TokenIf) {

	}

	else {
		// Now, parse this expression and its unit.
		ast = lmk_parser_parseExpressionUnit(this, context);

		// Then we move forward
		token = lmk_parser_peek(this, 0);

		//? If this is an arithmetic operator
		if(lmk_isAssignmentOperator(token)) {
			ast = lmk_parser_parseAssignmentOperator(this, context, ast);
		}
	}

	return ast;
}

LmkAst* lmk_parser_parseFunctionAsValue(LmkParser* this, LmkAst* context) {
	return null;
}
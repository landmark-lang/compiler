#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>

static inline LmkAst* lmk_parser_parseFunctionType(LmkParser* this, LmkAst* function, LmkAst* type) {
	// TODO: Later on, actually return something different depending on if the function is an async, async*, or async**
	return type;
}

static inline LmkAst* lmk_parser_getParentLoop(LmkAst* ast) {
	LmkAst* ret = ast;

	while(ast->type != AST_While && ast->type != AST_Forever) {
		ret = ret->context;

		// If we reach the function yet there was no loop found...
		if(ret->type == AST_FunctionDeclaration) {
			return null; // Return null.
		}
	}

	return ret;
}

static inline LmkAst* lmk_parser_createFunctionType(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, -1);
	return lmk_ast_init(AST_FunctionalType, context, token->line, token->column, context->source);
}

static inline LmkFunctionId* lmk_parser_createFunctionId(LmkParser* this, LmkAst* context) {
	LmkFunctionId* id = lmk_alloc_alloc(__arena, sizeof(LmkFunctionId));
	id->full = lmk_str_init(null, true);
	id->params = lmk_vec_init(TypePointer);
	id->signature = lmk_str_init("fn", true);
	return id;
}

LmkAst* lmk_parser_parseFunctionDeclaration(LmkParser* this, LmkAst* context) {
	int flags = 0;
	LmkToken* token = lmk_parser_peek(this, 0); //  Look ahead

	if(token->type == TokenExternal) {
		// Eat the external token.
		lmk_parser_eat(this, TokenExternal, "the 'foreign' keyword while parsing a function.");

		// Look forward.
		token = lmk_parser_peek(this, 0);

		// This is external.
		flags |= ASTFlag_External;
	}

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

	// First check if this is what we want to see.
	if((ast->flags & ASTFlag_External) == ASTFlag_External) {
		lmk_parser_parseEndOfStatement(this);
	}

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
	LmkAst* fun = lmk_parser_getParentFunction(this, context);
	LmkFunction* function = fun->value.asFunction;

	if(token->type == TokenIf) {
		// First, eat the if token.
		lmk_parser_eat(this, TokenIf, "the 'if' token to start the declaration of a conditional execution body");

		// Next, create the if ast.
		ast = lmk_ast_init(AST_If, context, token->line, token->column, context->source);
		LmkIf* control = ast->value.asIf;

		// Look at the next token.
		token = lmk_parser_peek(this, 0);

		// If we find a left parenthesis...
		if(token->type == TokenLParen) {
			if(__compiler->warningLevel > LMK_LEVEL_WARNING_NONE) {
				__lmkPrintWarning(this->file->raw, "Unnecessary parenthesis around the conditional expression for a control structure (if, when, or while)", token->line, token->column);
			}
		}

		// Then we need to do something about this.
		control->condition = lmk_parser_parseExpression(this, context);

		//! If this is not a boolean expression...
		if(!lmk_isBoolean(control->condition)) {
			char buffer[1024];
			snprintf(buffer, 1024, "Expected a boolean expression because the validating expression of any if control structure must be a boolean. Instead of '%s', we found a '%s'.", "std::lmk::base::boolean", lmk_getTypename(control->condition)->raw);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		// Keep this in here.
		token = lmk_parser_peek(this, 0);

		//? If the next token is a semicolon
		if(token->type == TokenSemicolon) {
			lmk_parser_eat(this, TokenSemicolon, "a semicolon to close the body of the if expression");
		}

		//? If the next token is a brace
		else if(token->type == TokenLBrace) {
			//! Eat the opening brace
			lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this if block");

			// Look ahead.
			token = lmk_parser_peek(this, 0);

			// While this is not the end of the if expression's body.
			while(token->type != TokenRBrace) {
				lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			//! Eat the closing brace
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to end the body of this if block");
		}

		else {
			//* Parse the next statement and add it to the function.
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast));
		}

		// Let us look at the next token with a certain kind of detail.
		token = lmk_parser_peek(this, 0);

		//? If we find the else token
		if(token->type == TokenElse) {
			// First, eat the else token
			lmk_parser_eat(this, TokenElse, "the 'else' token to start the body of this else branch");

			//* Mark and create the else branch
			control->elseBranch = lmk_ast_init(AST_Else, context, token->line, token->column, context->source);

			// Look ahead to the next token.
			token = lmk_parser_peek(this, 0);

			//? If the next token is a semicolon
			if(token->type == TokenSemicolon) {
				lmk_parser_eat(this, TokenSemicolon, "a semicolon to close the body of the else expression");
			}

			//? If the next token is a brace
			else if(token->type == TokenLBrace) {
				//! Eat the opening brace
				lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this else block");

				// Look ahead.
				token = lmk_parser_peek(this, 0);

				// While this is not the end of the if expression's body.
				while(token->type != TokenRBrace) {
					lmk_ast_addChild(control->elseBranch, lmk_parser_parseStatementInFunction(this, control->elseBranch));

					// There might be a need for this so move the token forward by 1 context.
					token = lmk_parser_peek(this,  0);
				}

				//! Eat the closing brace
				lmk_parser_eat(this, TokenRBrace, "a right brace '}' to end the body of this else block");
			}

			else {
				//* Parse the next statement and add it to the function.
				lmk_ast_addChild(control->elseBranch, lmk_parser_parseStatementInFunction(this, control->elseBranch));
			}
		}
	}

	else if(token->type == TokenWhen) {
		// First, eat the if token.
		lmk_parser_eat(this, TokenWhen, "the 'when' token to start the declaration of a conditional execution body");

		// Next, create the if ast.
		ast = lmk_ast_init(AST_When, context, token->line, token->column, context->source);
		LmkIf* control = ast->value.asIf;

		// Look at the next token.
		token = lmk_parser_peek(this, 0);

		// If we find a left parenthesis...
		if(token->type == TokenLParen) {
			if(__compiler->warningLevel > LMK_LEVEL_WARNING_NONE) {
				__lmkPrintWarning(this->file->raw, "Unnecessary parenthesis around the conditional expression for a control structure (if, when, or while)", token->line, token->column);
			}
		}

		// Then we need to do something about this.
		control->condition = lmk_parser_parseExpression(this, context);

		//! If this is not a boolean expression...
		if(!lmk_isBoolean(control->condition)) {
			char buffer[1024];
			snprintf(buffer, 1024, "Expected a boolean expression because the validating expression of any when control structure must be a boolean. Instead of '%s', we found a '%s'.", "std::lmk::base::boolean", lmk_getTypename(control->condition)->raw);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		// Keep this in here.
		token = lmk_parser_peek(this, 0);

		//? If the next token is a semicolon
		if(token->type == TokenSemicolon) {
			lmk_parser_eat(this, TokenSemicolon, "a semicolon to close the body of the when expression");
		}

		//? If the next token is a brace
		else if(token->type == TokenLBrace) {
			//! Eat the opening brace
			lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this when block");

			// Look ahead.
			token = lmk_parser_peek(this, 0);

			// While this is not the end of the if expression's body.
			while(token->type != TokenRBrace) {
				lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			//! Eat the closing brace
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to end the body of this when block");
		}

		else {
			//* Parse the next statement and add it to the function.
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast));
		}
	}

	else if(token->type == TokenWhile) {
		// First, eat the if token.
		lmk_parser_eat(this, TokenWhile, "the 'while' token to start the declaration of a conditional execution body");

		// Next, create the if ast.
		ast = lmk_ast_init(AST_While, context, token->line, token->column, context->source);
		LmkIf* control = ast->value.asIf;

		// Look at the next token.
		token = lmk_parser_peek(this, 0);

		// If we find a left parenthesis...
		if(token->type == TokenLParen) {
			if(__compiler->warningLevel > LMK_LEVEL_WARNING_NONE) {
				__lmkPrintWarning(this->file->raw, "Unnecessary parenthesis around the conditional expression for a control structure (if, when, or while)", token->line, token->column);
			}
		}

		// Then we need to do something about this.
		control->condition = lmk_parser_parseExpression(this, context);

		//! If this is not a boolean expression...
		if(!lmk_isBoolean(control->condition)) {
			char buffer[1024];
			snprintf(buffer, 1024, "Expected a boolean expression because the validating expression of any while control structure must be a boolean. Instead of '%s', we found a '%s'.", "std::lmk::base::boolean", lmk_getTypename(control->condition)->raw);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		// Keep this in here.
		token = lmk_parser_peek(this, 0);

		//? If the next token is a semicolon
		if(token->type == TokenSemicolon) {
			lmk_parser_eat(this, TokenSemicolon, "a semicolon to close the body of the while expression");
		}

		//? If the next token is a brace
		else if(token->type == TokenLBrace) {
			//! Eat the opening brace
			lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this while block");

			// Look ahead.
			token = lmk_parser_peek(this, 0);

			// While this is not the end of the if expression's body.
			while(token->type != TokenRBrace) {
				lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			//! Eat the closing brace
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to end the body of this while block");
		}

		else {
			//* Parse the next statement and add it to the function.
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast));
		}
	}

	else if(token->type == TokenForever) {
		// First, eat the else token
		lmk_parser_eat(this, TokenForever, "the 'forever' token to start the body of this forever loop");

		//* Mark and create the else branch
		ast = lmk_ast_init(AST_Forever, context, token->line, token->column, context->source);

		// Look ahead to the next token.
		token = lmk_parser_peek(this, 0);

		//? If the next token is a brace
		if(token->type == TokenLBrace) {
			//! Eat the opening brace
			lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this forever block");

			// Look ahead.
			token = lmk_parser_peek(this, 0);

			// While this is not the end of the if expression's body.
			while(token->type != TokenRBrace) {
				lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			//! Eat the closing brace
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to end the body of this forever block");
		}

		else {
			//* Parse the next statement and add it to the function.
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast));
		}
	}

	else if(token->type == TokenLet) {
		// First, parse the variable declaration
		ast = lmk_parser_parseVariableDeclaration(this, context);

		// Next, modify the flags appropriately.
		ast->scope |= ASTScope_Local;

		// The end of a statement is gone.
		lmk_parser_parseEndOfStatement(this);
	}

	else if(token->type == TokenReturn) {
		//! First, eat the return token.
		lmk_parser_eat(this, TokenReturn, "the 'return' keyword to signify the return value of a given function");

		// Parse the value to return.
		LmkAst* value = lmk_parser_parseExpression(this, context);
		LmkAst* dataType = lmk_getDataType(value);

		//* Our AST is a directive statement built like this.
		ast = lmk_parser_makeDirectiveStatement(this, context, ASTDirective_Return, value, null);

		//* If this function's type is not undefined.
		if(is_not_undefined(function->returnType)) {
			//! If this type is not coherent with what we expect...
			if(!lmk_str_equals(function->typename, dataType->alias)) {
				char buffer[512];
				snprintf(
					buffer, 512, 
					"The function '%s' cannot return a '%s' because the return type has already been bound as '%s'",
					is_undefined(fun->alias) ? "<?>" : fun->alias->raw, 
					is_undefined(dataType->alias) ? "<?>" : dataType->alias->raw,
					is_undefined(function->typename) ? "<?>" : function->typename->raw);
				__lmkPrintError(this->file, buffer, value->line, value->column, true);
			}
		}

		else {
			function->returnType = dataType;
			function->type = lmk_getValueType(value);
			function->typename = function->returnType->alias;
		}

		// The end of a statement is gone.
		lmk_parser_parseEndOfStatement(this);
	}

	else if(token->type == TokenLock) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenLock, "lock statement while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* lhs = lmk_parser_parseExpressionUnit(this, context);
		LmkAst* namespace = lmk_parser_getParentNamespace(this, context);

		//? If this AST is not an identifier...
		if(lhs->type != AST_Identifier) {
			__lmkPrintError(this->file, "The right hand side of a lock expression must be a variable or field identifier", token->line, token->column, true);
		}

		// After that, we put the lock statement in there.
		ast = lmk_parser_makeDirectiveStatement(this, context, ASTDirective_Lock, lhs, namespace);

		//? Now we can modify the variable.
		lhs->flags |= ASTFlag_Locked;
		lhs->value.tagged->value.asValue->locker = namespace;

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);
	}

	else if(token->type == TokenUnlock) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenUnlock, "unlock statement while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* lhs = lmk_parser_parseExpressionUnit(this, context);
		LmkAst* namespace = lmk_parser_getParentNamespace(this, context);

		//? If this AST is not an identifier...
		if(lhs->type != AST_Identifier) {
			__lmkPrintError(this->file, "The right hand side of an unlock expression must be a variable or field identifier", token->line, token->column, true);
		}

		// Get the locked variable.
		LmkVariable* lockedVar = lhs->value.tagged->value.asValue;

		//? If the namespace that this was locked in is not the same one you want to unlock it in.
		if(lockedVar->locker != namespace) {
			__lmkPrintError(this->file, "Attempted to unlock a variable outside of the namespace it was locked in", token->line, token->column, true);
		} 

		// After that, we put the lock statement in there.
		ast = lmk_parser_makeDirectiveStatement(this, context, ASTDirective_Unlock, lhs, namespace);

		//? Now we can modify the variable.
		lhs->flags |= ASTFlag_Locked; // TODO: remove this flag eventually.
		lockedVar->locker = null;

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);
	}

	else if(token->type == TokenDelete) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenDelete, "delete statement while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* lhs = lmk_parser_parseExpressionUnit(this, context);

		//? If this AST is not an identifier...
		if(lhs->type != AST_Identifier) {
			__lmkPrintError(this->file, "The right hand side of a delete expression must be a variable or field identifier", token->line, token->column, true);
		}

		// After that, we put the lock statement in there.
		ast = lmk_parser_makeDirectiveStatement(this, context, ASTDirective_Delete, lhs, null);

		//? Now we can modify the variable.
		lhs->flags |= ASTFlag_Moved;

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);
	}

	else if(token->type == TokenBlock) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenBlock, "block statement while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* lhs = lmk_parser_parseExpressionUnit(this, context);

		//? If this AST is not a function call...
		if(lhs->type != AST_FunctionCall || (lhs->type == AST_FunctionCall && !((lhs->flags & ASTFlag_Async) == ASTFlag_Async || (lhs->flags & ASTFlag_AsyncStream) == ASTFlag_AsyncStream))) {
			__lmkPrintError(this->file, "The right hand side of a block expression must be a function call with a Runnable<T> result.", token->line, token->column, true);
		}

		// After that, we put the lock statement in there.
		ast = lmk_parser_makeDirectiveStatement(this, context, ASTDirective_Block, lhs, null);

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);
	}

	else if(token->type == TokenUpdate) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenUpdate, "block statement while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* lhs = lmk_parser_parseExpressionUnit(this, context);

		//? If this AST is not an identifier...
		if(lhs->type != AST_Identifier) {
			__lmkPrintError(this->file, "The left hand side of an update-to expression must be a variable or field identifier", token->line, token->column, true);
		}

		//? This is fair enough.
		lmk_parser_eat(this, TokenTo, "a `to` token after the identifier you wish to use as an alias AND before the expression you wish it to alias");

		//? Eat the expression on the right hand side.
		LmkAst* rhs = lmk_parser_parseExpressionUnit(this, context);

		//? If this AST is not an identifier...
		if(rhs->type != AST_Identifier) {
			__lmkPrintError(this->file, "The right hand side of an update-to expression must be a variable or field identifier", token->line, token->column, true);
		}

		// After that, we put the lock statement in there.
		ast = lmk_parser_makeDirectiveStatement(this, context, ASTDirective_Update, lhs, rhs);

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);
	}

	else if(token->type == TokenBreak) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenBreak, "break statement while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* loop = lmk_parser_parseExpressionUnit(this, context);

		//? If there is no loop.
		if(is_undefined(loop)) {
			__lmkPrintError(this->file, "Found a break statement outside of a loop.", token->line, token->column, true);
		}

		// After that, we put the lock statement in there.
		ast = lmk_parser_makeDirectiveStatement(this, context, ASTDirective_Break, loop, null);

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);
	}

	else if(token->type == TokenContinue) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenContinue, "continue statement while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* loop = lmk_parser_parseExpressionUnit(this, context);

		//? If there is no loop.
		if(is_undefined(loop)) {
			__lmkPrintError(this->file, "Found a continue statement outside of a loop.", token->line, token->column, true);
		}

		// After that, we put the lock statement in there.
		ast = lmk_parser_makeDirectiveStatement(this, context, ASTDirective_Continue, loop, null);

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);
	}

	else if(token->type == TokenDefer) {
		__lmkPrintError(this->file, "Unexpected use of the reserved keyword 'defer'. Although the Landmark language currently reserves this keyword, it is not in any use right now.", token->line, token->column, true);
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

		// The end of a statement is gone.
		lmk_parser_parseEndOfStatement(this);
	}

	return ast;
}

LmkAst* lmk_parser_parseFunctionAsValue(LmkParser* this, LmkAst* context) {
	int flags = 0;
	LmkToken* token = lmk_parser_peek(this, 0); //  Look ahead

	// This is the first one.
	if(token->type == TokenAsync) {
		lmk_parser_eat(this, TokenAsync, "the 'async' keyword while parsing a function as value declaration");
		token = lmk_parser_peek(this, 0);

		// Let's check out what comes next.
		if(token->type == TokenMultiply) {
			lmk_parser_eat(this, TokenMultiply, "the '*' token while parsing an async function as value declaration.");
			flags |= ASTFlag_AsyncVoid;
		}

		else if(token->type == TokenPow) {
			lmk_parser_eat(this, TokenMultiply, "the '**' token while parsing an async function as value declaration.");
			flags |= ASTFlag_AsyncStream;
		}

		else {
			flags |= ASTFlag_Async;
		}
	}

	// Let's eat the function keyword next.
	token = lmk_parser_eat(this, TokenFunction, "the 'fn' keyword to start the declaration of a function");

	LmkAst* ast = lmk_ast_init(AST_FunctionDeclaration, context, token->line, token->column, context->source);
	LmkFunction* function = ast->value.asFunction;
	function->returnType = lmk_parser_createFunctionType(this, context);
	LmkFunctionalType* fnType = function->returnType->value.asFunctionalType;

	// Set up the functional type.
	char tempest[32];
	memset(tempest, 0, 32);
	snprintf(tempest, 32, "%p", ast);

	// Initialize the ID of this AST
	ast->id = lmk_str_init("fn__", true);
	lmk_str_push(ast->id, tempest);

	// This is fine.
	lmk_str_push_char(ast->id, '('); // Push the opening parenthesis to the ID of the function.
	lmk_str_push_char(function->signature, '('); // Push the opening parenthesis to the signature of the function.
	lmk_str_push_char(fnType->signature, '(');

	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the parameter list of this function.");
	token = lmk_parser_peek(this, 0);

	//? While this is not the ends of the arguments list
	while(token->type != TokenRParen) {
		// Parse a single parameter... as an expression.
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
			lmk_str_push(fnType->signature, "mut ");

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
		lmk_str_pushString(fnType->signature, type->alias);

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		//? If we find a comma...
		if(token->type != TokenRParen) {
			// Push the comma too.
			lmk_str_push(ast->id, ", ");
			lmk_str_push(function->signature, ", ");
			lmk_str_push(fnType->signature, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "a comma to separate the list of arguments in a function declaration\n");
		}

		// When we are done with anything we need to be doing... just do this.
		token = lmk_parser_peek(this, 0);
		lmk_vec_push(function->params, param); // Push this up to it.
		lmk_vec_push(fnType->params, type);
	}

	// Eat the closing parenthesis
	lmk_parser_eat(this, TokenRParen, "a closing parenthesis to start the parameter list of this function.");

	// Append the closing parenthesis to the ID's
	lmk_str_push_char(ast->id, ')'); // Push the opening parenthesis to the ID of the function.
	lmk_str_push_char(function->signature, ')'); // Push the opening parenthesis to the signature of the function.
	lmk_str_push_char(fnType->signature, ')');

	// Look ahead to sync the state.
	token = lmk_parser_peek(this, 0);

	// This is fair.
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

	// Return this because it is what we need.
	return ast;
}

LmkAst* lmk_parser_parseFunctionCall(LmkParser* this, LmkAst* context) {
	// Let's look at the token on top for a bit.
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkFunctionId* fnId = lmk_parser_createFunctionId(this, context);
	LmkAst* foundClass = null;
	LmkAst* ast = lmk_ast_init(AST_FunctionCall, context, token->line, token->column, context->source);
	LmkFunctionCall* fnCall = ast->value.asFunctionCall;
	fnCall->id = fnId;

	// If this is the 'Self' token.
	if(token->type == TokenSelf) {
		// Eat the 'Self' token first.
		lmk_parser_eat(this, TokenSelf, "the 'Self' token that symbolizes a constructor call.");

		// See what comes after self.
		foundClass = lmk_parser_getParentClass(this, context);

		// We did not find this.
		if(is_undefined(foundClass)) {
			__lmkPrintError(this->file, "The 'Self' keyword is only valid when used inside a class or base body.", token->line, token->column, true);
		}

		// This is fine 
		LmkClass* class = foundClass->value.asClass;
		fnId->tag = lmk_str_cloneString(foundClass->id);

		// If this class has a template
		if(is_not_undefined(class->template)) {
			// Assign the right function template.
			fnId->template = class->template;

			// Set the full function ID.
			lmk_str_pushString(fnId->full, foundClass->id);
			lmk_str_pushString(fnId->full, class->template->value);
		}

		else {
			lmk_str_pushString(fnId->full, foundClass->id);
		}
	}

	else {
		// Eat the identifier of this function.
		lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of a function");

		// Assign this as the tag of the function.
		fnId->tag = lmk_str_cloneString(token->value);
		lmk_str_pushString(fnId->full, fnId->tag);

		// First, try to find the class.
		foundClass = lmk_parser_getClassDeclaration(this, context, fnId->tag);

		// If this is is a template next.
		token = lmk_parser_peek(this, 0);

		//? If this is valid generic parametric
		if(token->type == TokenLesser) {
			fnId->template = lmk_parser_parseTemplateUtilization(this, context);
			lmk_str_pushString(fnId->full, fnId->template->value);
		}

		// This is the class in question.
		LmkAst* old = foundClass;

		//? If we found a class in the first instance.
		if(is_not_undefined(old)) {
			foundClass = lmk_ast_getChild(foundClass->context, fnId->tag, false);
		}

		//? If we could not find the substituted class but there was a class in the first place.
		if(is_undefined(foundClass) && is_not_undefined(old)) {
			foundClass = lmk_parser_substituteTypeTemplate(this, context, old, fnId->template);
		}
	}

	// Push the opening parenthesis to the... string.// Concatenate this to this one.
	lmk_str_push_char(fnId->full, '(');
	lmk_str_push_char(fnId->signature, '(');
	
	// This is fair.
	lmk_parser_eat(this, TokenLParen, "left parenthesis '(' to start the list of arguments.");
	token = lmk_parser_peek(this, 0);

	//? While this is not the end of the argument list.
	while(token->type != TokenRParen) {
		//* The flags of this abstract syntax tree.
		uint32_t flags = 0;

		// if this token is the mut keyword.
		if(token->type == TokenMutable) {
			// Push the mutable keyword and one space to the identifier.
			lmk_str_push(fnId->full, "mut ");

			// Eat the mutable token
			lmk_parser_eat(this, TokenMutable, "???");

			// Make the parameter mutable.
			flags |= ASTFlag_Mutable;

			// Advance token to the next string.
			token = lmk_parser_peek(this, 0);
		}

		// If this even happens...
		LmkAst* param = lmk_parser_parseExpression(this, context);

		// If this is not a variable declaration
		if(param->resolvedType != AST_VariableDeclaration 
			&& param->resolvedType != AST_Identifier
			&& param->resolvedType != AST_FunctionCall 
			&& param->resolvedType != AST_FunctionDeclaration 
			&& param->symbolType != ASTSymbol_Literal
			&& param->resolvedType != AST_Expression) {
			__lmkPrintError(this->file, "Invalid parameter value type. Expected a variable, field, function call, or function declaration.", token->line, token->column, true);
		}

		// If this is mutable
		if((flags & TokenMutable) && !(param->flags & TokenMutable)) {
			__lmkPrintError(this->file, "Cannot pass this variable as mutable because it was not declared as mutable", param->line, param->column, true);
		}

		// Push this to the expression as it is.
		lmk_str_pushString(fnId->full, lmk_getTypename(param));
		lmk_str_pushString(fnId->signature, lmk_getTypename(param));

		// This is fair enough.
		lmk_vec_push(fnCall->params, param);
		lmk_vec_push(fnId->params, lmk_getDataType(param));

		// Look to see what comes next.
		token = lmk_parser_peek(this, 0);

		//? If this is a closing parenthesis.
		if(token->type != TokenRParen) {
			// Push the comma too.
			lmk_str_push(fnId->full, ", ");
			lmk_str_push(fnId->signature, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "a comma ',' while parsing the list of arguments in a function call\n");

			// Move forward and push this to the list of parameters.
			token = lmk_parser_peek(this, 0);
		}
	}

	// This is fine.
	lmk_parser_eat(this, TokenRParen, "a right parenthesis to close the list of arguments");
	lmk_str_push_char(fnId->full, ')');
	lmk_str_push_char(fnId->signature, ')');

	// First try to look for the function.
	LmkAst* function = lmk_parser_getSymbol(this, context, fnId->full);

	// If we found a class but no function...
	if(is_not_undefined(foundClass) && is_undefined(function)) {
		function = lmk_ast_getChild(foundClass, fnId->full, false);
	}

	// If this function is not defined.
	if(is_undefined(function)) {
		// Find the parent function.
		LmkAst* fParen = lmk_ast_getParentFunction(context);

		//? If this is undefined.
		if(is_not_undefined(fParen) && lmk_str_equals(fnId->full, fParen->id)) {
			function = fParen;
		}

		//? If this is probably a constructor...
		if(is_undefined(function) && is_not_undefined(foundClass) && foundClass->type == AST_ClassDeclaration) {
			// This should be the function.
			function = lmk_ast_getChild(foundClass, fnId->full, false);
		}

		//? If this is still undefined, then this is probably a variable that is a functional one.
		if(is_undefined(function)) {
			// Look for this.
			function = lmk_parser_getFunctionById(this, context, fnId);
		}
	}

	// If this function is undefined...
	if(is_undefined(function)) {
		char buffer[1024];
		snprintf(buffer, 1024, "We could not locate any function or constructor defined at this scope with the matching identifier '%s'", fnId->full->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Set the type information.
	fnCall->parent = function;
	fnCall->returnType = lmk_getDataType(function);
	fnCall->typename = lmk_getTypename(function);

	// Return null.
	return ast;
}

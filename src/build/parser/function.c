#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>

static inline LmkAst* lmk_parser_getParentLoop(LmkAst* ast) {
	LmkAst* ret = ast;

	while(ret->type != AST_While && ret->type != AST_Forever) {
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
	id->params = lmk_vec_init(TypePointer);
	return id;
}

LmkAst* lmk_parser_parseFunctionDeclaration(LmkParser* this, LmkAst* context, LmkAst* parent) {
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
	LmkAst* ast = lmk_ast_init(AST_FunctionDeclaration, parent, token->line, token->column, parent->source);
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
	}

	// Next, move forward by one token, again.
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the argument list of this function.");
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	// Push this to the signature
	lmk_str_push_char(function->signature, '(');

	// While this is not the end of the arguments list.
	while(token->type != TokenRParen) {
		// If we have found an instance reference...
		if(index == 0 && (token->type == TokenMutable || token->type == TokenThis)) {
			if(!(parent->type == AST_BaseDeclaration || parent->type == AST_EnumDeclaration || parent->type == AST_ClassDeclaration)) {
				__lmkPrintError(this->file, "Found a class method that is not inside of a class or a base. This means that we found syntax that looks like 'this' or 'mut this' outside of a class method.", token->line, token->column, true);
			}

			// You found an object.
			foundObject = true;

			// Declare the AST for this parameter.
			LmkAst* param = lmk_ast_init(AST_VariableDeclaration, ast, token->line, token->column, ast->source);
			param->scope |= ASTScope_Local; // This is local to a function.
			param->flags |= ASTFlag_Final; // This is final, meaning that you cannot
			param->id = str_clone("this"); // The ID of this one, is `this`.
			param->value.asValue->typeClass = parent;
			param->value.asValue->type = ValueType_Concrete;
			param->value.asValue->typename = parent->alias; // Set this up properly.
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
		LmkAst* param = lmk_ast_init(AST_VariableDeclaration, ast, token->line, token->column, ast->source);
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

			// Push this one.
			lmk_str_push(function->signature, "mut ");

			//* Remember that this is a mutable parameter.
			param->flags |= ASTFlag_Mutable;

			// Move to what is next. 
			token = lmk_parser_peek(this, 0);
		}

		// Parse this type at the context of this AST. JUST in case this is a generic function.
		LmkAst* type = lmk_parser_parseTypeIdentifier(this, context, ast);

		// Fair enough.
		if(is_undefined(type)) {
			__lmkPrintError(this->file, "This symbol does not name a type.", token->line, token->column, true);
			return null;
		}

		//* Update the type information on this variable.
		param->value.asValue->typeClass = type;
		param->value.asValue->typename = type->alias; // Set this up properly.

		//* Update the index of this parameter inside the
		param->value.asValue->location = function->locals++;

		//* We do am like this ooo
		if(type->type == AST_GenericType) {
			param->value.asValue->type = ValueType_Template;
		}

		else if(type->type == AST_TupleType) {
			param->value.asValue->type = ValueType_Tuple;
		}

		else if(type->type == AST_FunctionalType) {
			param->value.asValue->type = ValueType_Functional;
		}

		else {
			param->value.asValue->type = ValueType_Concrete;
		}

		// Push this to the signature.
		lmk_str_pushString(function->signature, type->alias);

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		//? If we find a comma...
		if(token->type != TokenRParen) {
			// Push this to the signature
			lmk_str_push(function->signature, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "a comma to separate the list of arguments in a function declaration\n");

			// When we are done with anything we need to be doing... just do this.
			token = lmk_parser_peek(this, 0);
		}

		lmk_vec_push(function->params, param); // Push this up to it.
		index++; // Increase this by 1.	
	}

	// Push this to the signature
	lmk_str_push_char(function->signature, ')');

	// Set the alias.
	lmk_parser_setAliasFromContext(this, parent, ast); // Set the alias of this symbol here.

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

		LmkAst* type = lmk_parser_parseTypeIdentifier(this, context, ast);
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
		// If this is still undefined...
		function->returnType = lmk_parser_getClassDeclaration(this, context, str_clone("fn"));
		function->typename = function->returnType->alias;
		function->type = ValueType_Concrete;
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
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));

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
		lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));

		// The end of a statement is gone.
		lmk_parser_parseEndOfStatement(this);
	}

	// Return this.
	return ast;
}

LmkAst* lmk_parser_parseFunctionalType(LmkParser* this, LmkAst* context, LmkAst* parent) {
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
		LmkAst* param = lmk_parser_parseTypeIdentifier(this, context, parent);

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

LmkAst* lmk_parser_parseStatementInFunction(LmkParser* this, LmkAst* context, LmkAst* parent) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = null;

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
		control->condition = lmk_parser_parseExpression(this, context, parent);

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
				lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			//! Eat the closing brace
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to end the body of this if block");
		}

		else {
			//* Parse the next statement and add it to the function.
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));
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
					lmk_ast_addChild(control->elseBranch, lmk_parser_parseStatementInFunction(this, control->elseBranch, control->elseBranch));

					// There might be a need for this so move the token forward by 1 context.
					token = lmk_parser_peek(this,  0);
				}

				//! Eat the closing brace
				lmk_parser_eat(this, TokenRBrace, "a right brace '}' to end the body of this else block");
			}

			else {
				//* Parse the next statement and add it to the function.
				lmk_ast_addChild(control->elseBranch, lmk_parser_parseStatementInFunction(this, control->elseBranch,control->elseBranch));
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
		control->condition = lmk_parser_parseExpression(this, context, parent);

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
				lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			//! Eat the closing brace
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to end the body of this when block");
		}

		else {
			//* Parse the next statement and add it to the function.
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));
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
		control->condition = lmk_parser_parseExpression(this, context, parent);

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
				lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			//! Eat the closing brace
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to end the body of this while block");
		}

		else {
			//* Parse the next statement and add it to the function.
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));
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
				lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			//! Eat the closing brace
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to end the body of this forever block");
		}

		else {
			//* Parse the next statement and add it to the function.
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));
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

		//* This is the value in question.
		LmkAst* value = null;

		//? If what comes next is not a semicolon.
		if(lmk_parser_peek(this, 0)->type != TokenSemicolon) {
			// Parse the value to return.
			value = lmk_parser_parseExpression(this, context, parent);
		}

		//* Our AST is a directive statement built like this.
		ast = lmk_parser_makeDirectiveStatement(this, context, ASTDirective_Return, value, null);

		// The end of a statement is gone.
		lmk_parser_parseEndOfStatement(this);
	}

	else if(token->type == TokenLock) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenLock, "lock statement while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* lhs = lmk_parser_parseExpressionUnit(this, context, parent);
		LmkAst* namespace = lmk_parser_getParentNamespace(this, context);

		//? If this AST is not an identifier...
		if(lhs->resolvedType != AST_Identifier) {
			__lmkPrintError(this->file, "The right hand side of a lock expression must be a variable or field identifier", token->line, token->column, true);
		}

		// After that, we put the lock statement in there.
		ast = lmk_parser_makeDirectiveStatement(this, context, ASTDirective_Lock, lhs, namespace);

		//? Now we can modify the variable.
		lhs->flags |= ASTFlag_Locked;

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);
	}

	else if(token->type == TokenUnlock) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenUnlock, "unlock statement while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* lhs = lmk_parser_parseExpressionUnit(this, context, parent);
		LmkAst* namespace = lmk_parser_getParentNamespace(this, context);

		//? If this AST is not an identifier...
		if(lhs->resolvedType != AST_Identifier) {
			__lmkPrintError(this->file, "The right hand side of an unlock expression must be a variable or field identifier", token->line, token->column, true);
		} 

		// After that, we put the lock statement in there.
		ast = lmk_parser_makeDirectiveStatement(this, context, ASTDirective_Unlock, lhs, namespace);

		// We are at the end of the statement so you can eat it up.
		lmk_parser_parseEndOfStatement(this);
	}

	else if(token->type == TokenDelete) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenDelete, "delete statement while parsing function body.");

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* lhs = lmk_parser_parseExpressionUnit(this, context, parent);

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
		LmkAst* lhs = lmk_parser_parseExpressionUnit(this, context, parent);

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
		LmkAst* lhs = lmk_parser_parseExpressionUnit(this, context, parent);

		//? If this AST is not an identifier...
		if(lhs->resolvedType != AST_Identifier) {
			__lmkPrintError(this->file, "The left hand side of an update-to expression must be a variable or field identifier", token->line, token->column, true);
		}

		//? This is fair enough.
		lmk_parser_eat(this, TokenTo, "a `to` token after the identifier you wish to use as an alias AND before the expression you wish it to alias");

		//? Eat the expression on the right hand side.
		LmkAst* rhs = lmk_parser_parseExpressionUnit(this, context, parent);

		//? If this AST is not an identifier...
		if(rhs->resolvedType != AST_Identifier) {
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
		LmkAst* loop = lmk_parser_getParentLoop(context);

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
		LmkAst* loop = lmk_parser_getParentLoop(context);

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
		ast = lmk_parser_parseExpressionUnit(this, context, parent);

		// Then we move forward
		token = lmk_parser_peek(this, 0);

		//? If this is an arithmetic operator
		if(lmk_isAssignmentOperator(token)) {
			ast = lmk_parser_parseAssignmentOperator(this, context, parent, ast);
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
	ast->flags |= flags; // This is perfect.
	ast->scope |= ASTScope_Local; // We use this for anonymous functions.

	LmkFunction* function = ast->value.asFunction;
	function->returnType = lmk_parser_createFunctionType(this, context);
	function->type = ValueType_Functional; // This is functional

	LmkFunctionalType* fnType = function->returnType->value.asFunctionalType;

	// Set up the functional type.
	char tempest[32];
	memset(tempest, 0, 32);
	snprintf(tempest, 32, "%p", ast);

	// Initialize the ID of this AST
	ast->id = lmk_str_init("fn__", true);
	lmk_str_push(ast->id, tempest);

	// This is fine.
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

			// Push to the signatures of the function.
			lmk_str_push(function->signature, "mut ");
			lmk_str_push(fnType->signature, "mut ");

			//* Remember that this is a mutable parameter.
			param->flags |= ASTFlag_Mutable;

			// Move to what is next. 
			token = lmk_parser_peek(this, 0);
		}

		// Parse this type at the context of this AST. JUST in case this is a generic function.
		LmkAst* type = lmk_parser_parseTypeIdentifier(this, context, ast);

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
		lmk_str_pushString(function->signature, type->alias);
		lmk_str_pushString(fnType->signature, type->alias);

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		//? If we find a comma...
		if(token->type != TokenRParen) {
			// Push the comma too.
			lmk_str_push(function->signature, ", ");
			lmk_str_push(fnType->signature, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "a comma to separate the list of arguments in a function declaration\n");

			// When we are done with anything we need to be doing... just do this.
			token = lmk_parser_peek(this, 0);
		}

		lmk_vec_push(function->params, param); // Push this up to it.
		lmk_vec_push(fnType->params, type);
	}

	// Eat the closing parenthesis
	lmk_parser_eat(this, TokenRParen, "a closing parenthesis to start the parameter list of this function.");

	// Append the closing parenthesis to the ID's
	lmk_str_push_char(function->signature, ')'); // Push the opening parenthesis to the signature of the function.
	lmk_str_push_char(fnType->signature, ')');

	// This is fair enough.
	function->returnType->alias = fnType->signature;
	function->typename = fnType->signature;

	// Assign a tag to this function.
	function->tag = ast->id;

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
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));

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
		lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast, ast));

		// The end of a statement is gone.
		lmk_parser_parseEndOfStatement(this);
	}	

	// Return this because it is what we need.
	return ast;
}

LmkAst* lmk_parser_parseFunctionCall(LmkParser* this, LmkAst* context, LmkAst* parent) {
	// Let's look at the token on top for a bit.
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkFunctionId* fnId = lmk_parser_createFunctionId(this, context);
	LmkAst* ast = lmk_ast_init(AST_FunctionCall, context, token->line, token->column, context->source);
	LmkFunctionCall* fnCall = ast->value.asFunctionCall;
	fnCall->id = fnId;

	// If this is the 'Self' token.
	if(token->type == TokenSelf) {
		// Eat the 'Self' token first.
		lmk_parser_eat(this, TokenSelf, "the 'Self' token that symbolizes a constructor call.");

		// See what comes after self.
		LmkAst* foundClass = lmk_parser_getParentClass(this, context);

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
		}
	}

	else {
		// Eat the identifier of this function.
		lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of a function");

		// Assign this as the tag of the function.
		fnId->tag = lmk_str_cloneString(token->value);

		// If this is is a template next.
		token = lmk_parser_peek(this, 0);

		//? If this is valid generic parametric
		if(token->type == TokenLesser) {
			fnId->template = lmk_parser_parseTemplateUtilization(this, context, context);
		}
	}

	// This is fair.
	lmk_parser_eat(this, TokenLParen, "left parenthesis '(' to start the list of arguments.");
	token = lmk_parser_peek(this, 0);

	//? While this is not the end of the argument list.
	while(token->type != TokenRParen) {
		//* The flags of this abstract syntax tree.
		uint32_t flags = 0;

		// if this token is the mut keyword.
		if(token->type == TokenMutable) {
			// Eat the mutable token
			lmk_parser_eat(this, TokenMutable, "???");

			// Make the parameter mutable.
			flags |= ASTFlag_Mutable;

			// Advance token to the next string.
			token = lmk_parser_peek(this, 0);
		}

		// If this even happens...
		LmkAst* param = lmk_ast_init(AST_FunctionArgument, context, token->line, token->column, context->source); 
		LmkAst* arg = lmk_parser_parseExpression(this, context, parent);

		// The flags of this argument should be passed to it.
		param->flags |= flags;
		param->value.asArgument = arg;

		// If this is not a variable declaration
		if(arg->resolvedType != AST_VariableDeclaration 
			&& arg->resolvedType != AST_Identifier
			&& arg->resolvedType != AST_FunctionCall 
			&& arg->resolvedType != AST_FunctionDeclaration 
			&& arg->symbolType != ASTSymbol_Literal
			&& arg->resolvedType != AST_Expression) {
			__lmkPrintError(this->file, "Invalid parameter value type. Expected a variable, field, function call, or function declaration.", token->line, token->column, true);
		}

		// If this is mutable
		if((flags & TokenMutable) && !(arg->flags & TokenMutable)) {
			__lmkPrintError(this->file, "Cannot pass this variable as mutable because it was not declared as mutable", arg->line, arg->column, true);
		}

		// This is fair enough.
		lmk_vec_push(fnCall->params, param);
		lmk_vec_push(fnId->params, param);

		// Look to see what comes next.
		token = lmk_parser_peek(this, 0);

		//? If this is a closing parenthesis.
		if(token->type != TokenRParen) {
			// Eat the comma
			lmk_parser_eat(this, TokenComma, "a comma ',' while parsing the list of arguments in a function call\n");

			// Move forward and push this to the list of parameters.
			token = lmk_parser_peek(this, 0);
		}
	}

	// This is fine.
	lmk_parser_eat(this, TokenRParen, "a right parenthesis to close the list of arguments");

	// Return null.
	return ast;
}

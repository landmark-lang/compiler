#include <lmc/parser.h>
#include <lmk/console.h>
#include <lmc/build.h>

LmkAst* lmk_parseFunctionDeclaration(LmkParser* this, LmkAst* context) {
	/// The token of current interest.
	LmkToken* token = lmk_parser_peek(this, 0);

	/// Is this function an asynchronous runnable?
	boolean async = token->type == TokenRunnable;

	// Eat the function keyword we have there.
	lmk_parser_eat(this, async ? TokenRunnable : TokenFunction, "the 'function' or 'runnable' keyword");

	/// The abstract syntax tree that represents this function.
	LmkAst* ast = lmk_ast_init(async ? LmkAstType_RunnableDeclaration : LmkAstType_FunctionDeclaration);
	ast->line = token->line;
	ast->column = token->column;
	ast->mutable = false;
	ast->context = context;
	ast->children = lmk_vec_init(Pointer);
	ast->children->mutable = true;

	ast->lhs = lmk_ast_init(LmkAstType_Parametric);
	ast->lhs->line = token->line;
	ast->lhs->column = token->column;
	ast->lhs->mutable = false;
	ast->lhs->id = str_clone("$functionParams");
	ast->lhs->context = ast;
	ast->lhs->children = lmk_vec_init(Pointer);
	ast->lhs->children->mutable = true;

	// After eating the type of function... what comes next logically is the identifier of the function.
	token = lmk_parser_eat(this, TokenIdentifier, "a valid Landmark identifier which represents the name of this function");

	// If we made it this far...
	LmkString* typeName = null;
	LmkString* dataType = null;
	LmkAst* typeClass = null;

	// The fullname of the function that we use to keep track of overrides
	LmkString* uniqueID = lmk_str_init_sized(token->value->raw, true, token->value->length);
	lmk_str_push_char(uniqueID, '('); // Push the opening parenthesis

	// Look forward  to sync this correctly
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	// If this is a template definition
	if(token->type == TokenLesser) {
		// First eat the less than symbol
		lmk_parser_eat(this, TokenLesser, "???? Lesser than in type templates ????");

		// Look to the next token
		token = lmk_parser_peek(this, 0);

		LmkAst* templateGroup = lmk_ast_init(LmkAstType_TemplateDefinition);
		templateGroup->line = token->line;
		templateGroup->column = token->column;
		templateGroup->children = lmk_vec_init(Pointer);
		templateGroup->children->mutable = true;
		templateGroup->id = str_clone("$templateGroup");

		// While this is not the end of the template type declaration
		while(token->type != TokenGreater) {
			// Define the abstract syntax tree for this template
			LmkAst* template = lmk_ast_init(LmkAstType_TypeIdentifier);
			template->line = token->line;
			template->column = token->column;
			template->symbolType = LmkSymbolType_List;

			// First, parse the typename token
			lmk_parser_eat(this, TokenTypename, "the `type` keyword to start the declaration of this current template parameter");
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier for this template parameter");
			
			// Save the identifier of this template so we know what to use to replace it in the future.
			template->id = token->value;
			token = lmk_parser_peek(this, 0); // Look ahead one more time.

			if(token->type == TokenLogicalEquals) {
				// For the list of valid substitutions		
				template->lhs = lmk_ast_init(LmkAstType_TupleLiteral);
				template->lhs->children = lmk_vec_init(Pointer);
				template->lhs->children->mutable = true;
				template->lhs->symbolType = LmkSymbolType_List;

				// First, eat the '==' token.
				lmk_parser_eat(this, TokenLogicalEquals, "??? Cause is '==' in while parsing function template ???");
				lmk_parser_eat(this, TokenLParen, "left parenthesis '(' to indicate the beginning of the list of valid types for a functional template type substitution");

				// This is the current token we are looking at.
				token = lmk_parser_peek(this, 0);

				// While this is not the end of the valid substitutions
				while(token->type != TokenRParen) {
					// This seems fun to do.
					token = lmk_parser_eat(this, TokenIdentifier, "expected an identifier that denotes the name of a base");
					LmkAst* result = lmk_getClassDeclaration(this, token->value); // Find the base class that has that name

					// If this is not a base implementation
					if(is_not_undefined(result) && result->type != LmkAstType_BaseDefinition) {
						__lmkPrintError(this->file, "This identifier does not denote a base that a type can inherit from", token->line, token->column, true);
					}

					// Now, we look for the base that has this identifier.
					if(is_not_undefined(result)) {
						lmk_vec_push(template->lhs->children, result);
					}

					// Look away at the end of this.
					token = lmk_parser_peek(this, 0);

					// If this is a comma
					if(token->type == TokenComma) {
						lmk_parser_eat(this, TokenComma, "?? Comma while parsing valid substitutions for function template ??");
						token = lmk_parser_peek(this, 0);
					}
				}

				// Eat the right parenthesis.
				lmk_parser_eat(this, TokenRParen, "?? Right Paren ??");

				// Advance this to keep the parser synchronized
				token = lmk_parser_peek(this, 0);
			}

			if(token->type == TokenLogicalNot) {
				// For the list of invalid substitutions
				template->rhs = lmk_ast_init(LmkAstType_TupleLiteral);
				template->rhs->children = lmk_vec_init(Pointer);
				template->rhs->children->mutable = true;
				template->rhs->symbolType = LmkSymbolType_List;

				// First, eat the '==' token.
				lmk_parser_eat(this, TokenLogicalNot, "??? Cause is '!=' in while parsing function template ???");
				lmk_parser_eat(this, TokenLParen, "left parenthesis '(' to indicate the beginning of the list of valid types for a functional template type substitution");

				// This is the current token we are looking at.
				token = lmk_parser_peek(this, 0);

				// While this is not the end of the valid substitutions
				while(token->type != TokenRParen) {
					// This seems fun to do.
					token = lmk_parser_eat(this, TokenIdentifier, "expected an identifier that denotes the name of a base");
					LmkAst* result = lmk_getClassDeclaration(this, token->value); // Find the base class that has that name

					// If this is not a base implementation
					if(is_not_undefined(result) && result->type != LmkAstType_BaseDefinition) {
						__lmkPrintError(this->file, "This identifier does not denote a base that a type can inherit from", token->line, token->column, true);
					}

					// Now, we look for the base that has this identifier.
					if(is_not_undefined(result)) {
						lmk_vec_push(template->rhs->children, result);
					}

					// Look away at the end of this.
					token = lmk_parser_peek(this, 0);

					// If this is a comma
					if(token->type == TokenComma) {
						lmk_parser_eat(this, TokenComma, "?? Comma while parsing invalid substitutions for function template ??");
						token = lmk_parser_peek(this, 0);
					}
				}

				// Eat the right parenthesis.
				lmk_parser_eat(this, TokenRParen, "?? Right Paren ??");

				// Advance this to keep the parser synchronized
				token = lmk_parser_peek(this, 0);
			}

			// Add this template type to the function so we can move on with life.
			if(is_not_undefined(lmk_ast_getSymbolById(templateGroup, template->id))) { // if we've already declared this template
				__lmkPrintError(this->file, "Duplicate template parameter identifier", template->line, template->column, true);
			}

			// If we can proceed.
			lmk_ast_addChild(templateGroup, template);
			token = lmk_parser_peek(this, 0); // Look towards what comes next.

			// If this is a comma
			if(token->type == TokenComma) {
				lmk_parser_eat(this, TokenComma, "??? Eat the Comma for function template ???");
				token = lmk_parser_peek(this, 0); // Move forward so we can parse this correctly
			}
		}

		// First eat the less than symbol
		ast->template = templateGroup; // This is the template you are to use.
		lmk_parser_eat(this, TokenGreater, "???? Greater than in type templates ????");

		// Move the token forward to continue the normal parsing of this function type
		token = lmk_parser_peek(this, 0);
	}

	// Next, move forward by one token, again.
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the argument list of this function.");
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	// While this is not the end of the arguments list.
	while(token->type != TokenRParen) {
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

		// Assign the typename nonetheless
		LmkString* typeName = str_clone(lmk_getTypenameFromToken(this, token)); // This is the typename nonetheless
		LmkAst* typeClass = lmk_getClassDeclaration(this, token->value); // Get the class denoted by the type name.
		LmkString* dataType = null;

		// If the next token is a primitive type.
		if(token->type == TokenPrimitiveType) { // If this is a primitive type.
			token = lmk_parser_eat(this, TokenPrimitiveType, "ERROR in lmk_parseFunctionDeclaration(LmkParser *, LmkAst *). Failed to eat a token that denotes a primitive type.");
			dataType = str_clone(lmk_getTypenameFromToken(this, token));
		}

		else if(token->type == TokenFunction || token->type == TokenRunnable) {
			LmkAst* lhs = lmk_parseFunctionAsType(this, context);
			typeClass = lhs;
			typeName = lhs->typeName;
			dataType = lhs->dataType;
		}

		else {
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier of a class that denotes a type");
			dataType = token->value; // We do not do any lookups yet.
		}

		// Append these types to the parameter...
		param->dataType = dataType;
		param->typeName = typeName;
		param->typeClass = typeClass;

		// Append the right type to the uniqueID.
		lmk_str_pushString(uniqueID, dataType);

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
	}

	// Now, we expect to
	lmk_parser_eat(this, TokenRParen, "a right parenthesis ')' to close up the list of parameters in the function");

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

	// Now, just in case this function declaration has a type annotation...
	if(token->type == TokenColon) {
		// Eat the colon first.
		lmk_parser_eat(this, TokenColon, "????");

		// This is fair enough because even functions can return functions.
		LmkAst* type = lmk_parser_parseTypeForDeclaration(this, context);
		typeName = type->typeName;
		dataType = type->dataType;
		typeClass = type->typeClass;
	}

	else {
		typeName = str_clone(lmk_getTypeName(this, str_clone(async ? "runnable" : "function")));
		dataType = typeName;
		typeClass = lmk_getClassDeclaration(this, str_clone(async ? "runnable" : "function"));
	}

	// Assign the data type and things like that.
	ast->dataType = dataType;
	ast->typeName = typeName;
	ast->typeClass = typeClass;

	// Move the token forward once more.
	token = lmk_parser_peek(this, 0);

	// After the colon... we need to parse the function body.
	if(token->type == TokenLBrace) { // If this is an opening brace...
		lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this function/runnable");

		// After eating the left brace... shift the token to the next one.
		token = lmk_parser_peek(this,  0);

		// While this is not a closing brace...
		while(token->type != TokenRBrace) {
			// Parse the statement in the function and then add it to the body of the function as a child.
			lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));

			// There might be a need for this so move the token forward by 1 context.
			token = lmk_parser_peek(this,  0);
		}

		// Eat the closing brace after we are done.
		lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this function/runnable");

		// There might be a need for this so move the token forward by 1 context.
		token = lmk_parser_peek(this,  0);
	}

	else if(token->type == TokenSemicolon) {
		lmk_parser_eat(this, TokenSemicolon, "????");
	}

	else {
		// Parse the statement in the function and then add it to the body of the function as a child.
		lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));
	}

	// This is fair enough
	return ast;
}

LmkAst* lmk_parseStatementInFunction(LmkParser* this, LmkAst* function) {
	// Get the token at the top.
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this is an if expression
	if(token->type == TokenIf) {
		lmk_parser_eat(this, TokenIf, "???"); // Eat the if token first.

		LmkAst* ast = lmk_ast_init(LmkAstType_If);
		ast->line = token->line;
		ast->column = token->column;
		ast->id = str_clone("$if");
		ast->mutable = false;
		ast->context = function;
		ast->children = lmk_vec_init(Pointer);
		ast->children->mutable = true;

		// Next we expect an expresion that is a condition.
		LmkAst* condition = lmk_parser_parseExpression(this, function);

		// If this is not boolean, rant.
		if(!lmk_ast_isLogicalOperation(condition)) {
			__lmkPrintError(this->file, "Expected a boolean expression because the validating expression of any if control structure must be a boolean", condition->line, condition->column, true);
		}

		// The left hand side of the abstract syntax tree is the condition variable.
		ast->lhs = condition;

		// This is fair enough so it goes the way we wanted
		token = lmk_parser_peek(this, 0); // Look at the top right now.

		// If this is an opening brace...
		if(token->type == TokenLBrace) { // If this is an opening brace...
			lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this if block");

			// After eating the left brace... shift the token to the next one.
			token = lmk_parser_peek(this,  0);

			// While this is not a closing brace...
			while(token->type != TokenRBrace) {
				// Parse the statement in the function and then add it to the body of the function as a child.
				lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			// Eat the closing brace after we are done.
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this if block");
		}

		else {
			// Parse the statement in the function and then add it to the body of the function as a child.
			lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));
		}

		// Move forward by one context here.
		token = lmk_parser_peek(this, 0);

		// If this is an else block...
		if(token->type == TokenElse) {
			LmkAst* otherwise = lmk_ast_init(LmkAstType_Else);
			otherwise->line = token->line;
			otherwise->column = token->column;
			otherwise->mutable = false;
			otherwise->id = str_clone("$else");
			otherwise->context = function;
			otherwise->children = lmk_vec_init(Pointer);
			otherwise->children->mutable = true;

			// Eat this token
			lmk_parser_eat(this, TokenElse, "????ELSE????");
			token = lmk_parser_peek(this, 0); // Look ahead by one token.

			// This is fair enough.
			if(token->type == TokenLBrace) { // If this is an opening brace...
				lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of an else block");

				// After eating the left brace... shift the token to the next one.
				token = lmk_parser_peek(this,  0);

				// While this is not a closing brace...
				while(token->type != TokenRBrace) {
					// Parse the statement in the function and then add it to the body of the function as a child.
					lmk_ast_addChild(otherwise, lmk_parseStatementInFunction(this, otherwise));

					// There might be a need for this so move the token forward by 1 context.
					token = lmk_parser_peek(this,  0);
				}

				// Eat the closing brace after we are done.
				lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of an else block");
			}

			else {
				// Parse the statement in the function and then add it to the body of the function as a child.
				lmk_ast_addChild(otherwise, lmk_parseStatementInFunction(this, otherwise));
			}

			// The right hand side of the if expression is the else expression.
			ast->rhs = otherwise;
		}

		// Return the abstract syntax tree we have built.
		return ast;
	}

	else if(token->type == TokenLet) {
		// Parse the statement...
		LmkAst* ast = lmk_parseVariableDeclaration(this, function);

		// This is a local variable
		ast->scope |= LmkAstScope_Local;

		// Return the abstract syntax tree.
		return ast;
	}

	else if(token->type == TokenWhen) {
		lmk_parser_eat(this, TokenWhen, "???"); // Eat the if token first.

		LmkAst* ast = lmk_ast_init(LmkAstType_When);
		ast->line = token->line;
		ast->column = token->column;
		ast->id = str_clone("$when");
		ast->mutable = false;
		ast->context = function;
		ast->children = lmk_vec_init(Pointer);
		ast->children->mutable = true;

		// Next we expect an expresion that is a condition.
		LmkAst* condition = lmk_parser_parseExpression(this, function);

		// If this is not boolean, rant.
		if(!lmk_ast_isLogicalOperation(condition)) {
			printf("Condition Type: '%s'\n", lmk_str_toCString(condition->dataType));
			__lmkPrintError(this->file, "Expected a boolean expression because the validating expression of any when control structure must be a boolean", condition->line, condition->column, true);
		}

		// The left hand side of the abstract syntax tree is the condition variable.
		ast->lhs = condition;

		// This is fair enough so it goes the way we wanted
		token = lmk_parser_peek(this, 0); // Look at the top right now.

		// If this is an opening brace...
		if(token->type == TokenLBrace) { // If this is an opening brace...
			lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this when block");

			// After eating the left brace... shift the token to the next one.
			token = lmk_parser_peek(this,  0);

			// While this is not a closing brace...
			while(token->type != TokenRBrace) {
				// Parse the statement in the function and then add it to the body of the function as a child.
				lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			// Eat the closing brace after we are done.
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this when block");
		}

		else {
			// Parse the statement in the function and then add it to the body of the function as a child.
			lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));
		}

		// Return this abstract syntax tree.
		return ast;
	}

	else if(token->type == TokenWhile) {
		lmk_parser_eat(this, TokenWhile, "???"); // Eat the if token first.

		LmkAst* ast = lmk_ast_init(LmkAstType_While);
		ast->line = token->line;
		ast->column = token->column;
		ast->id = str_clone("$while");
		ast->mutable = false;
		ast->context = function;
		ast->children = lmk_vec_init(Pointer);
		ast->children->mutable = true;

		// Next we expect an expresion that is a condition.
		LmkAst* condition = lmk_parser_parseExpression(this, function);

		// If this is not boolean, rant.
		if(!lmk_ast_isLogicalOperation(condition)) {
			__lmkPrintError(this->file, "Expected a boolean expression because the validating expression of any while loop must be a boolean", condition->line, condition->column, true);
		}

		// The left hand side of the abstract syntax tree is the condition variable.
		ast->lhs = condition;

		// This is fair enough so it goes the way we wanted
		token = lmk_parser_peek(this, 0); // Look at the top right now.

		// If this is an opening brace...
		if(token->type == TokenLBrace) { // If this is an opening brace...
			lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this while loop");

			// After eating the left brace... shift the token to the next one.
			token = lmk_parser_peek(this,  0);

			// While this is not a closing brace...
			while(token->type != TokenRBrace) {
				// Parse the statement in the function and then add it to the body of the function as a child.
				lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			// Eat the closing brace after we are done.
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this while loop");
		}

		else {
			// Parse the statement in the function and then add it to the body of the function as a child.
			lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));
		}

		// Return this abstract syntax tree.
		return ast;
	}

	else if(token->type == TokenForever) {
		lmk_parser_eat(this, TokenForever, "???"); // Eat the if token first.

		LmkAst* ast = lmk_ast_init(LmkAstType_Forever);
		ast->line = token->line;
		ast->column = token->column;
		ast->id = str_clone("$forever");
		ast->mutable = false;
		ast->context = function;
		ast->children = lmk_vec_init(Pointer);
		ast->children->mutable = true;

		// This is fair enough so it goes the way we wanted
		token = lmk_parser_peek(this, 0); // Look at the top right now.

		// If this is an opening brace...
		if(token->type == TokenLBrace) { // If this is an opening brace...
			lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this forever loop");

			// After eating the left brace... shift the token to the next one.
			token = lmk_parser_peek(this,  0);

			// While this is not a closing brace...
			while(token->type != TokenRBrace) {
				// Parse the statement in the function and then add it to the body of the function as a child.
				lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));

				// There might be a need for this so move the token forward by 1 context.
				token = lmk_parser_peek(this,  0);
			}

			// Eat the closing brace after we are done.
			lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this forever loop");
		}

		else {
			// Parse the statement in the function and then add it to the body of the function as a child.
			lmk_ast_addChild(ast, lmk_parseStatementInFunction(this, ast));
		}

		// Return this abstract syntax tree.
		return ast;
	}

	// Now... a label.
	else if(token->type == TokenLabel) {
		lmk_parser_eat(this, TokenLabel, "??? LABEL ???");

		// What we use as the value of the label.
		LmkString* label = lmk_str_init("$", true);

		// Eat the token or... something like that.
		token = lmk_parser_eat(this, TokenIdentifier, "an identifier for this label. The identifier is allowed to comprise of underscores, alphabets, and numbers. However, it must either start with an underscore or an alphabetic character.");
		lmk_parser_eat(this, TokenColon, "a colon ':' after the identifier of the label to indicate what exactly the label is marking.");

		// Push the identifier to the label.
		lmk_str_pushString(label, token->value);

		// Build the label abstract syntax tree.
		LmkAst* ast = lmk_ast_init(LmkAstType_Label);
		ast->line = token->line;
		ast->column = token->column;
		ast->mutable = false;
		ast->typeName = str_clone("$label");
		ast->dataType = ast->typeName;
		ast->id = label;

		// Set the ALIAS
		lmk_setAliasFromContext(this, function, ast);

		// Return this abstract syntax tree.
		return ast;
	}

	else {
		// Parse the statement...
		LmkAst* ast = lmk_parser_parseStatement(this, function, false);

		// Parse the end of the statement.
		lmk_parser_parseEndOfStatement(this);

		// Return the abstract syntax tree.
		return ast;
	}
}

LmkAst* lmk_parseFunctionAsType(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);

	// Is this function asynchronous?
	boolean async = token->type == TokenRunnable;

	// Eat the runnable or function token.
	lmk_parser_eat(this, token->type, "?????");
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the type information for this function/runnable type");

	// Move the token forward and look at what comes next.
	token = lmk_parser_peek(this, 0);
	LmkString* typeID = lmk_str_init(async ? "runnable" : "function", true);
	lmk_str_push_char(typeID, '(');

	// THe abstract syntax we would be returning.
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionalType);
	ast->line = token->line;
	ast->column = token->column;
	ast->id = str_clone("$functionAsType");
	ast->typeClass = lmk_getClassDeclaration(this, token->value);
	ast->children = lmk_vec_init(Pointer);
	ast->children->mutable = true;
	ast->children->disposableItems = true;

	// While this is something like this.
	while(token->type != TokenRParen) {
		uint32_t flags = 0;

		// if this token is the mut keyword.
		if(token->type == TokenMutable) {
			// Eat the mutable token
			lmk_parser_eat(this, TokenMutable, "???");

			// Make the parameter mutable.
			flags |= LmkAstFlag_Mutable;

			// Advance token to the next string.
			token = lmk_parser_peek(this, 0);
		}

		// If this even happens...
		LmkAst* typeParam;

		// If this is... for an annoying reason a function as a type or value.
		if(token->type == TokenFunction || token->type == TokenRunnable) {
			if((flags & LmkAstFlag_Mutable) && __compiler->warningLevel > LMK_LEVEL_WARNING_NONE) {
				__lmkPrintWarning(this->file, "Functions or runnables can never be mutable even when used as a type declaration. Discarding qualifier.", token->line, token->column);
			}

			// How infinite.
			typeParam = lmk_parseFunctionAsType(this, context);

			// Now, we get the data type of this lad and push it to the uniqueID
			lmk_str_pushString(typeID, typeParam->typeName);
		}

		else {
			if(flags & LmkAstFlag_Mutable) {
				// Push the mutable keyword and one space to the identifier.
				lmk_str_push(typeID, "mut ");
			}

			typeParam = lmk_parser_parseStatement(this, context, false);
			typeParam->flags = flags;

			// Now, we get the data type of this lad and push it to the uniqueID
			lmk_str_pushString(typeID, typeParam->alias);
		}

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// If we find a comma...
		if(token->type == TokenComma) {
			// Push the comma too.
			lmk_str_push(typeID, ", ");

			// Eat the comma
			lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.\n");

			// Move forward and push this to the list of parameters.
			token = lmk_parser_peek(this, 0);
		}

		// This is what we to the top.
		lmk_vec_push(ast->children, typeParam);
	}

	lmk_parser_eat(this, TokenRParen, "a closing parenthesis ')' to close the body of this functional type.");
	lmk_str_push_char(typeID, ')');

	// Change this up a little bit.
	ast->typeName = typeID;
	ast->dataType = typeID;

	return ast;
}

LmkAst* lmk_parseFunctionAsValue(LmkParser* this, LmkAst* context) {
	LmkAst* ast = lmk_ast_init(LmkAstType_FunctionDeclaration);
	return ast;
}
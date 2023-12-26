#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>

static inline LmkFunctionId* lmk_parser_createFunctionId(LmkParser* this, LmkAst* context) {
	LmkFunctionId* id = lmk_alloc_alloc(__arena, sizeof(LmkFunctionId));
	id->params = lmk_vec_init(TypePointer);
	return id;
}

static inline LmkAst* lmk_parser_parseTupleItem(LmkParser* this, LmkAst* context, LmkAst* tuple) {
	// Eat the identifier.
	LmkToken* token = lmk_parser_eat(this, TokenTupleItem, "an identifier that denotes the name of a tuple item");
	LmkAst* ast = lmk_ast_init(AST_Identifier, tuple, context, token->line, token->column);
	ast->alias = token->value;

	// This is fair enough.
	return ast;
}

static inline LmkTemplate* lmk_getTemplate(LmkAst* this) {
	if(this->type == AST_ClassDeclaration) {
		return this->value.asClass->template;
	}

	else if(this->type == AST_BaseDeclaration) {
		return this->value.asBase->template;
	}

	else {
		return null;
	}
}

static inline LmkAst* lmk_parser_parseObjectMethodCall(LmkParser* this, LmkAst* parent, LmkAst* context, LmkAst* lhs) {
	LmkToken* token = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of a function");
	LmkAst* ast = lmk_ast_init(AST_FunctionCall, parent, context, token->line, token->column);
	
	// Handle the function call specifics.
	LmkFunctionCall* fnCall = ast->value.asFunctionCall;
	LmkFunctionId* fnId = lmk_parser_createFunctionId(this, context);
	fnCall->id = fnId;
	fnId->tag = lmk_str_cloneString(token->value);

	// If this is is a template next.
	token = lmk_parser_peek(this, 0);

	//? If this is valid generic parametric
	if(token->type == TokenLesser) {
		fnId->template = lmk_parser_parseTemplateUtilization(this, context, parent);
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

		if(token->type == TokenReference) {
			// Eat the reference token.
			lmk_parser_eat(this, TokenReference, "???");

			// This is a pass by reference bithces!!!!
			flags |= ASTFlag_Reference;

			// This is fair enough.
			token = lmk_parser_peek(this, 0);
		}

		// If this even happens...
		LmkAst* param = lmk_ast_init(AST_FunctionArgument, parent, context, token->line, token->column);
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

	// Return this AST.
	return ast;
}

static inline LmkAst* lmk_parser_parseObjectInScope(LmkParser* this, LmkAst* context, LmkAst* parent, LmkAst* lhs) {
	// Eat the identifier.
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkToken* ahead = lmk_parser_peek(this, 1);

	// Do this one on the right.
	if(ahead->type == TokenLParen) {
		return lmk_parser_parseObjectMethodCall(this, parent, context, lhs);
	}

	// This is fine.
	lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of a class property or a method");
	LmkAst* ast = lmk_ast_init(AST_Identifier, parent, context, token->line, token->column);
	ast->alias = token->value;
	ast->value.asIdentifier->tagged = null;

	// This is fair enough.
	return ast;
}

static inline LmkAst* lmk_parser_parseStaticInScope(LmkParser* this, LmkAst* context, LmkAst* parent, LmkAst* lhs) {
	// Look at the current token.
	LmkToken* token = lmk_parser_peek(this, 0);

	// Get this out of the way then.
	LmkAst* result = lmk_ast_getChild(lhs, token->value, false);

	//? If there is nothing to show
	if(is_undefined(result)) {
		return null; // Return null.
	}

	//? If the guy is a function declaration...
	if(result->type == AST_FunctionDeclaration) {
		LmkAst* old = result;
		result = lmk_parser_parseFunctionCall(this, context, parent);
		result->flags |= old->flags;
	}

	//? If this is a variable declaration...
	else if(result->type == AST_VariableDeclaration) {
		token = lmk_parser_peek(this, 1);

		// We need to check if this is a function call.
		if(token->type == TokenLParen) {
			LmkAst* old = result;
			result = lmk_parser_parseFunctionCall(this, context, parent);
			result->flags |= old->flags;
		}

		else {
			result = lmk_parser_buildIdentifierFor(this, parent, result);
		}
	}

	//? If this is a type declaration.
	else {
		// First, eat the identifier.
		lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of a valid type declared at this scope.");

		// Next, eat something else.
		token = lmk_parser_peek(this, 0);

		// If this is a lesser than symbol...
		if(token->type == TokenLesser && is_not_undefined(lmk_getTemplate(result))) {
			LmkTemplate* substitute = lmk_parser_parseTemplateUtilization(this, context, context);

			// Build the new identifier.
			LmkString* uid = lmk_str_init(null, true);
			lmk_str_pushString(uid, result->id);
			lmk_str_pushString(uid, substitute->value);

			//? Check if we have this already.
			LmkAst* old = result;
			result = lmk_ast_getChild(result->context, uid, false);

			//? If we do not have it
			if(is_undefined(result)) {
				// Create it!
				result = lmk_parser_substituteTypeTemplate(this, context, old, substitute);
			} 
		}
	}

	return result;
}

LmkAst* lmk_parser_parseObjectReference(LmkParser* this, LmkAst* context, LmkAst* parent, LmkAst* lhs) {
	LmkToken* token = lmk_parser_peek(this, 0);

	//? If this is not an object reference... you can go back now.
	if(is_undefined(lhs) || token->type != TokenDotClass) {
		return lhs;
	}

	// First, eat the dot token.
	lmk_parser_eat(this, TokenDotClass, "the '.' token to signify an object dereference operation");

	//? If the left hand side is a function call...
	if(lhs->type == AST_FunctionCall) {
		__lmkPrintError(lhs->source, "The left hand side of the '.' operator is not allowed to be a function call. It is suggested that you save this value into a variable and then use that variable as the left hand side.", lhs->line, lhs->column, true);
	}

	// Let's get this show on the road!
	LmkAst* ast = lmk_ast_init(AST_ObjectReference, parent, context, token->line, token->column);
	ast->flags |= lhs->flags;
	LmkExpression* expr = ast->value.asExpression;
	expr->op = ASTOp_ObjectReference;
	expr->lhs = lhs;

	// Look ahead.
	token = lmk_parser_peek(this, 0);

	//? If this is collecting the value of an item from a tuple...
	if(token->type == TokenTupleItem) {
		expr->op = ASTOp_TupleDereference;
		expr->rhs = lmk_parser_parseTupleItem(this, context, lhs);
	}

	else {
		expr->rhs = lmk_parser_parseObjectInScope(this, context, parent, lhs);
	}

	// Append the flags.
	ast->flags |= expr->rhs->flags;
	expr->rhs = lmk_parser_parseObjectReference(this, context, parent, expr->rhs);
	ast->resolvedType = expr->rhs->type;

	// For now just return null
	return ast;
}

LmkAst* lmk_parser_parseStaticReference(LmkParser* this, LmkAst* context, LmkAst* parent, LmkAst* lhs) {
	LmkToken* token = lmk_parser_peek(this, 0);

	//? If this is not an object reference... you can go back now.
	if(is_undefined(lhs) || token->type != TokenStaticReference) {
		return lhs;
	}

	// This is fair enough.
	token = lmk_parser_eat(this, TokenStaticReference, "the '::' token for dereferencing a member of a static context");

	// Next, we check what comes next.
	LmkAst* ast = lmk_ast_init(AST_StaticReference, parent, context, token->line, token->column);
	LmkExpression* ref = ast->value.asExpression;

	// This is fair.
	ref->op = ASTOp_StaticReference;

	// Merge with the flags on the left hand side.
	ast->flags |= lhs->flags;

	// This is fair enough.
	LmkAst* rhs = null;

	//* Let's consider the token ahead of us.
	LmkToken* ahead = lmk_parser_peek(this, 1);

	//? If what lies ahead is a parenthesis or left caret
	if(ahead->type == TokenLParen || ahead->type == TokenLesser) {
		// Get this up to speed with the identifiers.
		token = lmk_parser_peek(this, 0);

		//? Parse this probably complex static reference.
		rhs = lmk_parser_parseStaticInScope(this, context, parent, lhs);
	}

	else {
		// Eat the identifier, first.
		token = lmk_parser_eat(this, TokenIdentifier, "an identifier that represents the name of this member of a static context");

		// Next, eat the something else.
		rhs = lmk_ast_getChild(lhs, token->value, false); 
	}

	//? If there is no such member.
	if(is_undefined(rhs)) {
		char buffer[512];
		snprintf(buffer, 512, "The type or namespace '%s' has no static member named '%s'. This might be because the class or namespace either contains no such definitions or this member is private.", lmk_str_toCString(lhs->alias), lmk_str_toCString(token->value));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	//? If this is a variable declaration...
	if(rhs->type == AST_VariableDeclaration) {
		rhs = lmk_parser_buildIdentifierFor(this, parent, rhs); 
	}

	//? If this was not declared as static.
	if((rhs->flags & ASTFlag_Static) != ASTFlag_Static) {
		char buffer[512];
		sprintf(buffer, "The type or namespace '%s' has no static member named '%s'. This member was not declared as static.", lmk_str_toCString(lhs->alias), lmk_str_toCString(token->value));
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Time to inspect this.
	LmkAst* correctNamespace = lmk_parser_getParentNamespace(this, lhs);
	LmkAst* argumentNamespace = lmk_parser_getParentNamespace(this, parent);

	if(lhs->type == AST_Namespace) {
		if((rhs->scope & ASTScope_Internal) == ASTScope_Internal 
			&& !lmk_str_equals(correctNamespace->alias, argumentNamespace->alias)) {
			char buffer[512];
			sprintf(buffer, "The namespace '%s' has no static member named '%s'. This might be because the namespace either contains no such definitions or this member is private. (Pervert 👀)", lmk_str_toCString(lhs->alias), lmk_str_toCString(rhs->id));
			printf("Failed: '%c%c' && ('%s' === '%s') from  %s\n",
				(rhs->scope & ASTScope_Internal) == ASTScope_Internal ? 'i' : (rhs->scope & ASTScope_Declared) == ASTScope_Declared ? 'd' : '?',
				(rhs->scope & ASTScope_Public) == ASTScope_Public ? 'p' : (rhs->scope & ASTScope_Classified) == ASTScope_Classified ? 'c' : 
				(rhs->scope & ASTScope_Exclusive) == ASTScope_Exclusive ? 'e' : '?',
				lmk_str_toCString(correctNamespace->alias), lmk_str_toCString(argumentNamespace->alias), lmk_str_toCString(rhs->alias)
			);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}
	}

	else {
		// First, we test to see if this object is classified and they do NOT come from the same class.
		if(((rhs->scope & ASTScope_Classified) == ASTScope_Classified || (rhs->scope  & ASTScope_Exclusive) == ASTScope_Exclusive)
			&& !lmk_str_equals(lhs->alias, rhs->context->alias)) {
			char buffer[512];
			sprintf(buffer, "The class '%s' has no static member named '%s'. This might be because the class either contains no such definitions or this member is private. (Pervert 👀)", lmk_str_toCString(lhs->alias), lmk_str_toCString(rhs->id));
			printf("Failed: '%c%c' && ('%s' === '%s')\n",
				rhs->scope & ASTScope_Declared ? 'd' : rhs->scope & ASTScope_Internal ? 'i' : '?',
				rhs->scope & ASTScope_Public ? 'p' : rhs->scope & ASTScope_Classified ? 'c' : rhs->scope & ASTScope_Exclusive? 'e' : '?',
				lmk_str_toCString(lhs->alias), lmk_str_toCString(rhs->context->alias)
			);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		if((rhs->scope & ASTScope_Internal) &&
			!lmk_str_equals(correctNamespace->alias, argumentNamespace->alias)) {
			char buffer[512];
			sprintf(buffer, "The class '%s' has no static member named '%s'. This might be because the class either contains no such definitions or this member is private. Are you a Pervert 👀?", lmk_str_toCString(lhs->alias), lmk_str_toCString(rhs->id));
			printf("Failed: '%s' && ('%s' === '%s') from '%s'\n",
				rhs->scope & ASTScope_Internal ? "true" : "false",
				lmk_str_toCString(correctNamespace->alias), lmk_str_toCString(argumentNamespace->alias), lmk_str_toCString(rhs->alias)
			);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}
	}

	// Assign the left hand side.
	ref->lhs = lhs;
	ref->rhs = lmk_parser_parseStaticReference(this, context, parent, rhs);
	ast->flags |= ref->rhs->flags;
	ast->resolvedType = ref->rhs->resolvedType;

	// For now just return null
	return ast;
}

LmkAst* lmk_parser_parseExpressionUnit(LmkParser* this, LmkAst* context,  LmkAst* parent) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* ast = null;

	if(token->type == TokenLiteralBoolean) {
		// First, eat the boolean literal.
		lmk_parser_eat(this, TokenLiteralBoolean, "a boolean literal. Internal error at " __FILE__);

		// Move along.
		ast = lmk_ast_init(AST_BooleanLiteral, parent, context, token->line, token->column);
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
		ast = lmk_ast_init(AST_IntLiteral, parent, context, token->line, token->column);
		LmkVariable* var = ast->value.asValue;

		// The alias of this literal is its value.
		ast->alias = token->value;

		// Assign the properties of the value type.
		var->type = ValueType_Concrete;
		var->typeClass = lmk_parser_getClassDeclaration(this, context, str_clone("int32"));
		var->typename = var->typeClass->alias;
	}

	else if(token->type == TokenLiteralFloat) {
		// First, eat the boolean literal.
		lmk_parser_eat(this, TokenLiteralFloat, "an integer literal. Internal error at " __FILE__);

		// Move along.
		ast = lmk_ast_init(AST_FloatLiteral, parent, context, token->line, token->column);
		LmkVariable* var = ast->value.asValue;

		// The alias of this literal is its value.
		ast->alias = token->value;

		// Assign the properties of the value type.
		var->type = ValueType_Concrete;
		var->typeClass = lmk_parser_getClassDeclaration(this, context, str_clone("float32"));
		var->typename = var->typeClass->alias;
	}

	else if(token->type == TokenLiteralNull) {
		// First, eat the boolean literal.
		lmk_parser_eat(this, TokenLiteralNull, "an integer literal. Internal error at " __FILE__);

		// Move along.
		ast = lmk_ast_init(AST_NullLiteral, parent, context, token->line, token->column);
		LmkVariable* var = ast->value.asValue;

		// The alias of this literal is its value.
		ast->alias = token->value;

		// Assign the properties of the value type.
		var->type = ValueType_Concrete;
		var->typeClass = lmk_parser_getClassDeclaration(this, context, str_clone("Optional"));
		var->typename = var->typeClass->alias;
	}

	else if(token->type == TokenLiteralString) {
		// First, eat the boolean literal.
		lmk_parser_eat(this, TokenLiteralString, "an integer literal. Internal error at " __FILE__);

		// Move along.
		ast = lmk_ast_init(AST_StringLiteral, parent, context, token->line, token->column);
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
		LmkAst* thisRef = lmk_ast_getChild(parent, str_clone("this"), true);

		// If you do not find it.
		if(is_undefined(thisRef)) {
			__lmkPrintError(this->file, "Found usage of the 'this' keyword outside of an instance class, method, or function.", token->line, token->column, true);
		}

		// Build an identifier for this and return it.
		ast = lmk_parser_buildIdentifierFor(this, parent, thisRef);
	}

	else if(token->type == TokenFunction) {
		return lmk_parser_parseFunctionAsValue(this, context, parent);
	}

	else if(token->type == TokenSuper) {
		// Eat this token.
		token = lmk_parser_eat(this, TokenSuper, "the 'Base' token while parsing an expression unit");

		// Get the class this statement lives inside of.
		LmkAst* class = lmk_parser_getParentClass(this, parent);

		//? If there is no such class...
		if(is_undefined(class) || class->type != AST_ClassDeclaration || is_undefined(class->value.asClass->base)) {
			char buffer[512];
			snprintf(buffer, 512, "The 'Base' keyword is only valid when used inside a base implementation body.");
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		// This AST has to be a structural reference of sorts.
		ast = lmk_parser_parseStaticReference(this, context, parent, class->value.asClass->base);
	}

	else if(token->type == TokenSelf) {
		// Let's check what is ahead.
		LmkToken* ahead = lmk_parser_peek(this, 1);

		// If this is a constructor...
		if(ahead->type == TokenLParen) {
			ast = lmk_parser_parseFunctionCall(this, context, parent);
		}

		else {
			// Eat this token.
			token = lmk_parser_eat(this, TokenSelf, "the 'Self' token while parsing an expression unit");

			// Get the class.
			LmkAst* class = lmk_parser_getParentClass(this, parent);

			// If this is not defined.
			if(is_undefined(class)) {
				char buffer[512];
				snprintf(buffer, 512, "The 'Self' keyword is only valid when used inside a class or base body.");
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// This AST has to be a structural reference of sorts.
			ast = lmk_parser_parseStaticReference(this, context, parent, class);
		}
	}

	else if(token->type == TokenLParen) {
		//! Eat the left parenthesis.
		lmk_parser_eat(this, TokenLParen, "an opening parenthesis '(' to mark the start of this grouped expression.");

		//* This is what we give back.
		ast = lmk_parser_parseExpression(this, context, parent); // The left hand side should typically be an expression parse away.
		
		//! Eat the closing right parenthesis.
		lmk_parser_eat(this, TokenRParen, "a closing parenthesis ')' to mark the end of this grouped expression.");
	}

	else if(token->type == TokenTuple) {
		lmk_parser_eat(this, TokenTuple, "the 'tuple' token when parsing a tuple as value");

		// Next, we eat the opening parenthesis
		lmk_parser_eat(this, TokenLParen, "an opening parenthesis '(' to define the body of this tuple");

		// Now, to declare a tuple.
		ast = lmk_ast_init(AST_TupleLiteral, parent, context, token->line, token->column);

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// Make this string so we can keep some kind of unique ID for this tuple.
		LmkString* str = lmk_str_init("tuple", true);
		lmk_str_push_char(str, '(');

		// While this is not the end.
		while(token->type != TokenRParen) {
			// Just add this into the tuple, whatever it is.
			// If this even happens...
			LmkAst* tupleItem = lmk_parser_parseExpression(this, context, parent);

			// Move the token forward once more.
			token = lmk_parser_peek(this, 0);

			// If we find a comma...
			if(token->type != TokenRParen) {
				// Now to push something to this tuple's value.
				lmk_str_push(str, ", ");

				// Eat the comma
				lmk_parser_eat(this, TokenComma, "a comma to separate the list of arguments in a tuple value.\n");

				// Move forward and push this to the list of parameters.
				token = lmk_parser_peek(this, 0);
			}

			// This is what we to the top.
			lmk_vec_push(ast->value.children, tupleItem);
		}

		// Push the closing parenthesis
		lmk_str_push_char(str, ')');

		if(ast->value.children->length < 1) {
			__lmkPrintError(this->file, "A tuple must have a length that is greater than or equal to 1.", token->line, token->column, true);
		}

		// After pushing the closing parenthesis... do not forget that this is the raw form of the tuple.
		ast->alias = str;

		// Eat the closing parenthesis
		lmk_parser_eat(this, TokenRParen, "a right parenthesis ')' to close the body of this tuple literal");
	}

	else if(token->type == TokenLBracket) {
		// Eat the opening square bracket.
		lmk_parser_eat(this, TokenLBracket, "an opening bracket '[' to define the start of this array literal");

		// Create the array literal first.
		ast = lmk_ast_init(AST_ArrayLiteral, parent, context, token->line, token->column);

		// Look ahead.
		token = lmk_parser_peek(this, 0);

		//? While we are still IN the array literal.
		while(token->type != TokenRBracket) {
			// Well... you can move forward.
			lmk_vec_push(ast->value.children, lmk_parser_parseExpression(this, context, parent));

			// Well... this is fair.
			token = lmk_parser_peek(this, 0);

			//? If this is not a square bracket
			if(token->type != TokenRBracket) {
				// This is fair enough.
				lmk_parser_eat(this, TokenComma, "the ',' token to separate the elements inside of this List literal");

				// This is fair enough.
				token = lmk_parser_peek(this, 0);
			}
		}

		//? If this does not have any children...
		if(ast->value.children->length < 1) {
			__lmkPrintError(ast->source, "A vector literal must contain at least 1 child. In order to create an empty Vector, consider calling the Vector(0) constructor.", ast->line, ast->column, true);
		}

		// Eat the closing square bracket.
		lmk_parser_eat(this, TokenRBracket, "an closing bracket ']' to define the end of this array literal");
	}

	else if(token->type == TokenIdentifier) {
		// Look ahead to find this one.
		LmkToken* ahead = lmk_parser_peek(this, 1);

		//? If this is a function call...
		if(ahead->type == TokenLParen) {
			return lmk_parser_parseFunctionCall(this, context, parent);
		}

		//* First, look for this.
		LmkAst* var = lmk_parser_getSymbol(this, parent, token->value);

		// If this has not been declared at this scope. 
		if(is_undefined(var)) {
			char buffer[512];
			snprintf(buffer, 512, "The identifier '%s' does not denote any variable, class property, or function declared at this scope. Every symbol must be declared before their usage. We do not have variable... hoisting.", token->value->raw);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		//? If this is a generic function or a constructor for a generic type....
		if((ahead->type == TokenLesser && (var->type == AST_FunctionDeclaration 
			|| var->type == AST_ClassDeclaration)) || ahead->type == TokenLParen) {
			return lmk_parser_parseFunctionCall(this, context, parent);
		}

		else if(ahead->type == TokenStaticReference) {
			// Fair enough.
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of a static context");

			// The left hand side of things.
			LmkAst* lhs = lmk_parser_getSymbol(this, parent, token->value);

			// If we could not find it.
			if(is_undefined(lhs)) {
				char buffer[512];
				snprintf(buffer, 512, "The identifier '%s' does not denote any symbol declared at this scope", token->value->raw);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// Push it forward while kicking it in overdrive.
			ast = lmk_parser_parseStaticReference(this, context, parent, lhs);
		}

		else {
			// Eat this identifier.
			lmk_parser_eat(this, TokenIdentifier, "an identifier that denotes the name of a variable");

			// If this has not been declared at this scope. 
			if(is_undefined(var)) {
				char buffer[512];
				snprintf(buffer, 512, "The identifier '%s' does not denote any variable or class property declared at this scope. All class properties and variables must be declared before their usage. We do not have variable... hoisting.", token->value->raw);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// Since we found the variable...
			ast = lmk_parser_buildIdentifierFor(this, parent, var);
		}
	}

	else if(token->type == TokenSizeOf) {
		// Check the size of this one.
		lmk_parser_eat(this, TokenSizeOf, "the 'sizeof' expression to get the size of a given type");

		// This is fair.
		lmk_parser_eat(this, TokenLParen, "an opening parenthesis before the identifier of the type we are trying to parse.");

		// After that, parse the type.
		LmkAst* type = lmk_parser_parseTypeIdentifier(this, context, parent);

		// This is closed.
		lmk_parser_eat(this, TokenRParen, "a closing parenthesis after the identifier of the type we are trying to parse.");

		// This is fair.
		ast = lmk_parser_buildExpression(this, parent, ASTOp_SizeOf, type, null);
	}

	else if(token->type == TokenTypename) {
		// Check the size of this one.
		lmk_parser_eat(this, TokenTypename, "the 'typename' expression to get the runtime identifier of a given type in string format");

		// This is fair.
		lmk_parser_eat(this, TokenLParen, "an opening parenthesis before the identifier of the type we are trying to parse.");

		// After that, parse the type.
		LmkAst* type = lmk_parser_parseTypeIdentifier(this, context, parent);

		// This is closed.
		lmk_parser_eat(this, TokenRParen, "a closing parenthesis after the identifier of the type we are trying to parse.");

		// This is fair.
		ast = lmk_parser_buildExpression(this, parent, ASTOp_Typename, type, null);
	}

	else if(token->type == TokenTypeOf) {
		// Check the size of this one.
		lmk_parser_eat(this, TokenTypeOf, "the 'typeof' expression to get the runtime identifier of a given type in number format");

		// This is fair.
		lmk_parser_eat(this, TokenLParen, "an opening parenthesis before the identifier of the type we are trying to parse.");

		// After that, parse the type.
		LmkAst* type = lmk_parser_parseTypeIdentifier(this, context, parent);

		// This is closed.
		lmk_parser_eat(this, TokenRParen, "a closing parenthesis after the identifier of the type we are trying to parse.");

		// This is fair.
		ast = lmk_parser_buildExpression(this, parent, ASTOp_TypeOf, type, null);
	}

	else if(token->type == TokenAsync) {
		// First, eat the lock instruction.
		lmk_parser_eat(this, TokenAsync, "`async` statement while parsing function body.");

		// The directive we pass at the end.
		LmkOp op = ASTOp_Async;

		//? If this is an asterisk...
		if(lmk_parser_peek(this, 0)->type == TokenMultiply) {
			// This is wonderful.
			lmk_parser_eat(this, TokenMultiply, "a '*' to complete an async-void utilization.");

			// Yeah, we pass this here.
			op = ASTOp_AsyncVoid;
		}

		// Next, err... parse the identifier we are supposed to lock.
		LmkAst* lhs = lmk_parser_parseExpressionUnit(this, context, parent);

		//? If this AST is not a function call...
		if(lhs->resolvedType != AST_FunctionCall) {
			__lmkPrintError(this->file, "The right hand side of a block expression must be a function call with a Runnable<T> result.", token->line, token->column, true);
		}

		// After that, we put the lock statement in there.
		ast = lmk_parser_buildExpression(this, parent, op, lhs, null);
	}

	else {
		char buffer[512];
		snprintf(buffer, 512, "The token '%s' is not allowed in an expression.", token->value->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Return this but parse all the object references associated with it.
	return lmk_parser_parseSubscriptOperator(this, context, parent, 
		ast->symbolType == ASTSymbol_Literal ||
		ast->resolvedType == AST_FunctionCall ? 
		ast : 
		lmk_parser_parseObjectReference(this, context, parent, ast));
}

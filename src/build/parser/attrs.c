#include <lmc/parser.h>
#include <lmc/console.h>
#include <lmc/build.h>

static inline LmkAst* lmk_parser_parseAttribute(LmkParser* this, LmkAst* context) {
	// First, eat the annotation token.
	lmk_parser_eat(this, TokenAnnotation, "the annotation token '#' to signify that this is an attribute utilization");

	// After that, look forward.
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkString* id = token->value;

	// Now... look ahead again
	token = lmk_parser_peek(this, 1);

	// Mark the parent attribute.
	LmkAst* ast = null;

	// Now... let's eat the left parenthesis
	if(token->type == TokenStaticReference) {
		// Fetch the namespace.
		LmkAst* ns = lmk_ast_getChild(context, id, false);

		// Consume the namespace identifier and the static reference operator.
		lmk_parser_eat(this, TokenIdentifier, "an identifier for an attribute or the namespace it comes from");
		lmk_parser_eat(this, TokenStaticReference, "static reference. This is an internal error exhibited in " __FILE__);

		// If this is not a namespace... shout the shit out of everywhere.
		if(is_undefined(ns) && ns->type != AST_Namespace) {
			char buffer[512];
			snprintf(buffer, 512, "The identifier '%s' does not belong to any known namespace. This might be because you did not perform this import by an alias or you wrote the wrong identifier.", id->raw);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}

		// This is the attribute we want.
		lmk_parser_eat(this, TokenAnnotation, "the annotation token '#' to signify that this is an attribute utilization");
		ast = lmk_parser_parseFunctionCall(this, context, context);
	}

	else {
		ast = lmk_parser_parseFunctionCall(this, context, context);
	}

	// Now, change the type to an annotation.
	ast->type = ast->resolvedType = AST_Annotation;

	// Return this abstract syntax tree.
	return ast;
} 

LmkAst* lmk_parser_parseAttributeDeclaration(LmkParser* this, LmkAst* context) {
	lmk_parser_eat(this, TokenAttribute, "failed to eat 'attr' in declaration of an attribute.");	
	LmkToken* token = lmk_parser_eat(this, TokenIdentifier, "an identifier that represents the name of this attribute");

	// This is fair enough
	LmkAst* ast = lmk_ast_init(AST_AttributeDeclaration, context, context, token->line, token->column);

	// Fair enough... let's talk about it.
	ast->id = token->value;
	lmk_parser_setAliasFromContext(this, context, ast);

	// Now... let us check this identifier to see if it is a reserved word and this declaration was not made inside the base namespace.
	if(!lmk_ast_isValidId(ast->id)) {
		if(!lmk_str_equals(context->alias, lmk_ast_expectedLocation(ast->id))) {
			char buffer[512];
			snprintf(buffer, 512, "Illegal identifier. The identifier '%s' is reserved for a Landmark type or base and is not allowed for use by a user-level app or library.", token->value->raw);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
			return null;
		}

		// Since this is kind of valid...
		ast->flags |= ASTFlag_Native; // This is now native.
	}

	// This is fair enough.
	lmk_parser_eat(this, TokenLBrace, "an opening brace '{' to start the body of this attribute declaration.");

	// Move forward.
	token = lmk_parser_peek(this, 0);

	// This... is interesting.
	while(token->type != TokenRBrace) {
		// This is fine too.
		lmk_ast_addChild(ast, lmk_parser_parseAttributeBody(this, ast));

		// Look ahead when you're done.
		token = lmk_parser_peek(this, 0);
	}

	// A closing brace to start the body of this attribute declaration
	lmk_parser_eat(this, TokenRBrace, "an closing brace '}' to start the body of this attribute declaration");

	// Return this attribute declaration. Easy, write?
	return ast;
}

Vec(LmkAst*)* lmk_parser_parseAttributeReference(LmkParser* this, LmkAst* context) {
	Vec(LmkAst*)* attributes = lmk_vec_init(TypePointer);
	attributes->mutable = true;
	LmkToken* token = lmk_parser_peek(this, 0);

	// While this is an annotation.
	while(token->type == TokenAnnotation) {
		// Add this single attribute to the list of attributes.
		lmk_vec_push(attributes, lmk_parser_parseAttribute(this, context));

		// Look forward again.
		token = lmk_parser_peek(this, 0);
	}

	// Return the attributes.
	return attributes;	
}

LmkAst* lmk_parser_parseAttributeBody(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_eat(this, TokenSelf, "the 'Self' keyword to define a constructor"); // Look to what is next.
	LmkAst* ast = lmk_ast_init(AST_FunctionDeclaration, context, context->type == AST_Namespace ? context : context->context, token->line, token->column);
	ast->flags = ASTFlag_Static;

	LmkFunction* attribute = ast->value.asFunction;
	attribute->returnType = context; // This is this one in and of itself.
	attribute->typename = context->alias;
	attribute->type = ValueType_Concrete;

	// The fullname of the function that we use to keep track of overrides
	LmkString* uniqueID = lmk_str_init_sized(context->id->raw, true, context->id->length);
	lmk_str_push_char(uniqueID, '('); // Push the opening parenthesis

	// This is the ID of this function.
	ast->id = lmk_str_init("$attr_", true);
	lmk_str_pushString(ast->id, context->id);

	// Eat the left parenthesis for the
	lmk_parser_eat(this, TokenLParen, "an opening parenthesis to start the argument list of this constructor");
	token = lmk_parser_peek(this, 0); // Now, look at the token after the opening parenthesis.

	if(true) {
		// Push the `this` identifier...
		LmkAst* thisRef = lmk_ast_init(AST_VariableDeclaration, ast, context->context, token->line, token->column);
		thisRef->scope = ASTScope_Local; // This is local to the function.
		thisRef->flags |= ASTFlag_Mutable;
		thisRef->symbolType = ASTSymbol_Parameter;
		thisRef->id = str_clone("this");
		thisRef->value.asValue->typename = lmk_str_cloneString(context->alias);
		thisRef->value.asValue->typeClass = lmk_parser_getClassDeclaration(this, context, str_clone("LmkSymbol"));
		lmk_parser_setAliasFromContext(this, ast, thisRef);

		// This is fine too.
		lmk_vec_push(attribute->params, thisRef); // Push this up to it.
	}

	// While we are not at the end of this argument list... kind of.
	// While this is not the end of the arguments list.
	while(token->type != TokenRParen) {
		// Declare the AST for this parameter.
		LmkAst* param = lmk_ast_init(AST_VariableDeclaration, ast, ast->context, token->line, token->column);
		param->symbolType = ASTSymbol_Parameter;
		param->scope = ASTScope_Local; // This is local to the function.

		// Next, parse the identifier...
		token = lmk_parser_eat(this, TokenIdentifier, "a valid identifier that denotes the name of a function parameter");
		param->id = token->value;
		lmk_parser_setAliasFromContext(this, ast, param);

		// After that, eat a colon.
		lmk_parser_eat(this, TokenColon, "a colon that would have been before the type of this parameter");

		// Now, it is time to enter the round of types.
		token = lmk_parser_peek(this, 0);

		// If this was declared nullable.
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
			lmk_str_push(uniqueID, "mut ");

			// Eat the mutable token
			lmk_parser_eat(this, TokenMutable, "???");

			// Make the parameter mutable.
			param->flags |= ASTFlag_Mutable;
		}

		// If the next token is a primitive type.
		LmkAst* typeData = lmk_parser_parseTypeIdentifier(this, context, context);
		param->value.asValue->typeClass = typeData;
		param->value.asValue->typename = typeData->alias;

		// Append the right type to the uniqueID.
		lmk_str_pushString(uniqueID, typeData->alias);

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
		lmk_vec_push(attribute->params, param);
	}

	// Now, we expect to
	lmk_parser_eat(this, TokenRParen, "a right parenthesis ')' to close up the list of parameters in the constructor declaration");

	// The identifier is the value of the token in question.
	lmk_str_push_char(uniqueID, ')'); // Push the closing parenthesis
	ast->id = uniqueID;
	lmk_parser_setAliasFromContext(this, context, ast); // Set the identifier of the Alias of this function.

	// Look forward to the next token.
	token = lmk_parser_peek(this, 0);

	if(token->type == TokenSemicolon) {
		lmk_parser_eat(this, TokenSemicolon, "????");
	}

	else {
		// This is mutable.
		// Eat the closing brace.
		lmk_parser_eat(this, TokenLBrace, "a left brace '{' to start the body of this constructor");

		// After eating the left brace... shift the token to the next one.
		token = lmk_parser_peek(this,  0);

		// While this is not a closing brace...
		while(token->type != TokenRBrace) {
			// Parse the statement in the constructor and then add it to the body of the constructor as a child.
			lmk_ast_addChild(ast, lmk_parser_parseStatementInFunction(this, ast->context, ast));

			// There might be a need for this so move the token forward by 1 context.
			token = lmk_parser_peek(this,  0);
		}

		// Eat the closing brace after we are done.
		lmk_parser_eat(this, TokenRBrace, "a right brace '}' to close the body of this constructor");
	}

	// Return this abstract syntax tree.
	return ast;
}

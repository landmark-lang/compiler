#include <lmc/parser.h>
#include <lmc/build.h>
#include <lmk/console.h>


void terminate_unexpected_end_of_file(char* path, size_t line, size_t column) {
	__lmkPrintError(path, "Unexpected end of file", line, column, true);
}

boolean lmk_is_modifier_for_symbol(LmkToken* token) {
	return token->type == TokenScopeClass || token->type == TokenScopeNamespace 
		|| token->type == TokenUnsafe || token->type == TokenExternal 
		|| token->type == TokenNative || token->type == TokenStatic || token->type == TokenAsync;
}

boolean lmk_is_arithmetic_operator(LmkToken* token) {
	return token->type == TokenPlus || token->type == TokenMinus 
		|| token->type == TokenDivide || token->type == TokenDivideFloor 
		|| token->type == TokenMultiply || token->type == TokenPow 
		|| token->type == TokenModulus;
}

boolean lmk_is_bitwise_operator(LmkToken* token) {
	return token->type == TokenBitwiseAnd || token->type ==  TokenBitwiseLShift ||
	token->type == TokenBitwiseXor || token->type == TokenBitwiseRShift || token->type == TokenBitwiseOr;
}

/**
 This is used to check if a given operator denotes a logical operator.
*/
boolean lmk_is_logical_operator(LmkToken* token)  {
	return 	token->type == TokenLogicalAnd || token->type == TokenGreater ||
	 token->type == TokenGreaterOrEqual || token->type == TokenLesser ||
	 token->type == TokenLesserOrEqual || token->type == TokenLogicalNot ||
	 token->type == TokenLogicalEquals || token->type == TokenLogicalOr ||
	 token->type == TokenInstanceOf;
}

/**
 This is used to check if a given operator denotes a binary or unary operator.
*/
boolean lmk_is_operator(LmkToken* token) {
	return token->type == TokenAs ||  lmk_is_arithmetic_operator(token) || lmk_is_logical_operator(token) || lmk_is_bitwise_operator(token);
}

boolean lmk_is_assignment_operator(LmkToken* token) {
	return token->type == TokenAssignDivide || token->type == TokenAssignEqual 
	  || token->type == TokenAssignMinus || token->type == TokenAssignModulus 
	  || token->type == TokenAssignMultiply || token->type == TokenAssignPlus
	  || token->type == TokenAssignWhenNull || token->type == TokenAssignConstruct;
}

boolean lmk_isDeclaredInScope(LmkAst* context, LmkString* id) {
	LmkAst* child = lmk_vec_next(context->children);

	while(is_not_undefined(child)) {
		if(lmk_str_equals(child->id, id)) {
			context->children->cursor = 0;
			return true;
		}

		// So... we probably did not find it.
		child = lmk_vec_next(context->children);
	}
	
	// Reset the cursor.
	context->children->cursor = 0;
	return false;
}

LmkAst* lmk_getTemplateFromScope(LmkAst* context, LmkString* id) {
	if(is_undefined(context)) {
		return null;
	}

	// If this context has no template, look to its parent.
	if(is_undefined(context->template)) {
		// Navigate to the context of this context.
		return lmk_getTemplateFromScope(context->context, id);
	}

	// Save the state of the cursor here.
	size_t former = context->template->children->cursor;
	context->template->children->cursor = 0; // Reset that state.
	LmkAst* child = lmk_vec_next(context->template->children);

	while(is_not_undefined(child)) {
		if(lmk_str_equals(child->id, id)) {
			context->template->children->cursor = former;
			return child;
		}

		// So... we probably did not find it.
		child = lmk_vec_next(context->template->children);
	}

	// Reset the cursor.
	context->template->children->cursor = former;
	return lmk_getTemplateFromScope(context->context, id);
}

void lmk_terminateAlreadyDeclaredInScope(LmkParser* this, LmkAst* ast) {
	char buffer[1024];
	sprintf(buffer, "Unexpected redeclaration '%s'  because another symbol with the same unique ID has already been declared in this scope.", lmk_str_toCString(ast->id));
	__lmkPrintError(this->file, buffer, ast->line, ast->column, true);
}

char* lmk_getTypeName(LmkParser* this, LmkString* value) {
	// If this is a function type...
	if(str_equals(value, "fn")) {
		return "std::lmk::base::function";
	}

	else if(str_equals(value, "boolean")) {
		return "std::lmk::base::boolean";
	}

	else if(str_equals(value, "byte")) {
		return "std::lmk::base::byte";
	}

	else if(str_equals(value, "int")) {
		return "std::lmk::base::int";
	}

	/*else if(str_equals(value, "long")) {
		return "std::lmk::integer::long";
	}*/

	/*else if(str_equals(value, "very_long")) {
		return "std::lmk::integer::very_long";
	}*/

	else if(str_equals(value, "float")) {
		return "std::lmk::decimal::float";
	}

	/*else if(str_equals(value, "very_precise")) {
		return "std::lmk::decimal::very_precise";
	}*/

	else if(str_equals(value, "string")) {
		return "std::lmk::base::string";
	}

	else if(str_equals(value, "any")) {
		return "std::lmk::base::any";
	}

	else if(str_equals(value, "ObjectLifecycle")) {
		return "std::lmk::base::ObjectLifecycle";	
	}

	else if(str_equals(value, "Pointer")) {
		return "std::lmk::base::Pointer";
	}

	else if(str_equals(value, "array")) {
		return "std::lmk::base::array";
	}

	else if(str_equals(value, "tuple")) {
		return "std::lmk::base::tuple";
	}

	else if(str_equals(value, "KeyPair")) {
		return "std::lmk::base::KeyPair";
	}

	else if(str_equals(value, "Map")) {
		return "std::lmk::base::Map";
	}

	else if(str_equals(value, "Box")) {
		return "std::lmk::base::Box";
	}

	// If this is a primitive type and it is still not covered, it is more than likely a reserved keyword.
	else {
		return "std::lmk::base::object_i";
	}
}

char* lmk_getTypenameFromToken(LmkParser* this, LmkToken* token) {
	// First check if it is a reserved type
	if(str_equals_any(token->value, (char*[]){"very_long", "long","very_precise"}, 3)) {
		__lmkPrintError(this->file, "Found use of a reserved keyword. This is a keyword that is not yet implemented by the Landmark development team. You would know in the future when it is however implemented.", token->line, token->column, true);
		return "$reserved";
	}

	else {
		return lmk_getTypeName(this, token->value);
	}
}

LmkAst* lmk_parser_getSymbolById(LmkParser* this, LmkAst* ns, LmkString* name) {
	LmkAst* result = lmk_ast_getSymbolById(ns, name);

	LmkAst* namespace;

	// If this is not undefined...
	if(is_not_undefined(result)) {
		namespace = lmk_getParentNamespace(this, ns);	
		goto ending;
	}

	// This is what we do.
	namespace = lmk_vec_next(this->imports);

	// While there are still imports left.
	while(is_not_undefined(namespace)) {
		// If this is a namespace imported by alias...
		if((namespace->type == LmkAstType_Namespace && !lmk_str_contains(namespace->id, str_clone("::")))
		 	// or... it is not a namespace at all.
		 	|| namespace->type != LmkAstType_Namespace) {
			// If this just happens to be what we are looking for....
			if(lmk_str_equals(namespace->id, name)) {
				result = namespace; // Return it. It might have been imported individually.
				break;
			}

			// We move forward.
			namespace = lmk_vec_next(this->imports);
			continue; // We move forward if this is not a namespace.
		}

		result = lmk_ast_getSymbolById(namespace, name);

		// If we find it in this namespace... return it.
		if(is_not_undefined(result)) {
			break;
		}

		// We move forward.
		namespace = lmk_vec_next(this->imports);
	}

	// If this is not undefined and it is not a namespace access.
	ending:
	if(is_not_undefined(result) && result->type != LmkAstType_Namespace && result->flags & LmkAstFlag_Static) {
		if((result->scope & LmkAstScope_Internal) 
			&& !lmk_str_equals(namespace->alias, result->context->alias)) {
			char buffer[1024];
			sprintf(buffer, "The namespace '%s' has no static member named '%s'. This might be because the namespace either contains no such definitions or this member is private. Are you a Pervert? 👀", lmk_str_toCString(namespace->alias), lmk_str_toCString(result->id));
			printf("Failed: '%c%c' && ('%s' === '%s') from  %s\n",
				result->scope & LmkAstScope_Internal ? 'i' : result->scope & LmkAstScope_Declared ? 'd' : '?',
				result->scope & LmkAstScope_Public ? 'p' : result->scope & LmkAstScope_Classified ? 'c' : result->scope & LmkAstScope_Exclusive? 'e' : '?',
				lmk_str_toCString(result->context->alias), lmk_str_toCString(namespace->alias), lmk_str_toCString(result->alias)
			);
			LmkToken* token = lmk_parser_peek(this, 0);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}
	}

	// Return null
	this->imports->cursor = 0;
	return result;
}

LmkAst* lmk_parser_getSymbolByRaw(LmkParser* this, LmkAst* ns, LmkString* name) {
	LmkAst* result = lmk_ast_getSymbolByRaw(ns, name);

	LmkAst* namespace;

	// If this is not undefined...
	if(is_not_undefined(result)) {
		namespace = lmk_getParentNamespace(this, ns);	
		goto ending;
	}

	// This is what we do.
	namespace = lmk_vec_next(this->imports);

	// While there are still imports left.
	while(is_not_undefined(namespace)) {
		// If this is a namespace imported by alias...
		if((namespace->type == LmkAstType_Namespace && !lmk_str_contains(namespace->id, str_clone("::")))
		 	// or... it is not a namespace at all.
		 	|| namespace->type != LmkAstType_Namespace) {
			// If this just happens to be what we are looking for....
			if(lmk_str_equals(namespace->id, name)) {
				result = namespace; // Return it. It might have been imported individually.
				break;
			}

			// We move forward.
			namespace = lmk_vec_next(this->imports);
			continue; // We move forward if this is not a namespace.
		}

		result = lmk_ast_getSymbolByRaw(namespace, name);

		// If we find it in this namespace... return it.
		if(is_not_undefined(result)) {
			break;
		}

		// We move forward.
		namespace = lmk_vec_next(this->imports);
	}

	// If this is not undefined and it is not a namespace access.
	ending:
	if(is_not_undefined(result) && result->type != LmkAstType_Namespace && result->flags & LmkAstFlag_Static) {
		if((result->scope & LmkAstScope_Internal) 
			&& !lmk_str_equals(namespace->alias, result->context->alias)) {
			char buffer[1024];
			sprintf(buffer, "The namespace '%s' has no static member named '%s'. This might be because the namespace either contains no such definitions or this member is private. Are you a Pervert? 👀", lmk_str_toCString(namespace->alias), lmk_str_toCString(result->id));
			printf("Failed: '%c%c' && ('%s' === '%s') from  %s\n",
				result->scope & LmkAstScope_Internal ? 'i' : result->scope & LmkAstScope_Declared ? 'd' : '?',
				result->scope & LmkAstScope_Public ? 'p' : result->scope & LmkAstScope_Classified ? 'c' : result->scope & LmkAstScope_Exclusive? 'e' : '?',
				lmk_str_toCString(result->context->alias), lmk_str_toCString(namespace->alias), lmk_str_toCString(result->alias)
			);
			LmkToken* token = lmk_parser_peek(this, 0);
			__lmkPrintError(this->file, buffer, token->line, token->column, true);
		}
	}

	// Return null
	this->imports->cursor = 0;
	return result;
}

LmkAst* lmk_getClassDeclaration(LmkParser* this, LmkAst* context, LmkString* name) {
	// If this is a class and it points to itself... return it.
	if(is_not_undefined(context) && is_not_undefined(context->id)
		&& (
			context->type == LmkAstType_ClassDefinition || context->type == LmkAstType_BaseDefinition 
			|| context->type == LmkAstType_AttributeDefinition || context->type != LmkAstType_EnumDeclaration
		) 
		&& lmk_str_equals(context->id, name)) {
		return context;
	}

	LmkAst* namespace = context;

	while(namespace->type != LmkAstType_Namespace) {
		if(is_undefined(namespace->context)) {
			printf("\e[36mThe ast '%s' has no parent.\n\e[0m", lmk_str_toCString(lmk_ast_toString(namespace)));
			return null;
		}

		namespace = namespace->context;
	}

	// If we have not found it so far, then it does not exist.
	LmkAst *result = lmk_parser_getSymbolById(this, namespace, name);

	// If this is not a class
	if(
		is_not_undefined(result) && result->type != LmkAstType_ClassDefinition && result->type != LmkAstType_EnumDeclaration
		&& result->type != LmkAstType_BaseDefinition && result->type != LmkAstType_AttributeDefinition) {
		return null;
	}

	if(is_not_undefined(result) && (result->scope & LmkAstScope_Internal) 
		&& !lmk_str_equals(namespace->alias, result->context->alias)) {
		char buffer[1024];
		sprintf(buffer, "The namespace '%s' has no static member named '%s'. This might be because the namespace either contains no such definitions or this member is private. Are you a Pervert 👀", lmk_str_toCString(namespace->alias), lmk_str_toCString(result->id));
		printf("Failed: '%c%c' && ('%s' === '%s') from  %s\n",
			result->scope & LmkAstScope_Internal ? 'i' : result->scope & LmkAstScope_Declared ? 'd' : '?',
			result->scope & LmkAstScope_Public ? 'p' : result->scope & LmkAstScope_Classified ? 'c' : result->scope & LmkAstScope_Exclusive? 'e' : '?',
			lmk_str_toCString(result->context->alias), lmk_str_toCString(namespace->alias), lmk_str_toCString(result->alias)
		);
		LmkToken* token = lmk_parser_peek(this, 0);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	return result;
}

void lmk_setAliasFromContext(LmkParser* this, LmkAst* context, LmkAst* symbol) {
	// First, set up the value for this.
	LmkString* value = lmk_str_init(null, true);

	// Push the alias of the namespace first.
	lmk_str_pushString(value, context->alias);

	// If this comes from a class-like structure and the symbol is not static
	if((context-> type == LmkAstType_ClassDefinition || context->type == LmkAstType_AttributeDefinition ||
		context->type == LmkAstType_BaseDefinition) && !(symbol->flags & LmkAstFlag_Static)) {
		lmk_str_push_char(value, '.'); // Push the distance first.	
	}

	else if(context->type == LmkAstType_FunctionDeclaration) {
		lmk_str_push_char(value, '@'); // Push the distance first.
	}

	else {
		lmk_str_push(value, "::"); // Push the distance first.
	}

	// Push the string.
	lmk_str_pushString(value, symbol->id); // Push the identifier next.

	// This is now the alias for this symbol.
	symbol->alias = value;
}

LmkToken* lmk_parser_eat(LmkParser* this, TokenType expected, const char* errorMessage) {
	LmkToken* token = lmk_vec_next(this->tokens);

	if(is_undefined(token) || (token->type == TokenEof && expected != TokenEof)) {
		LmkToken* last = this->tokens->raw[this->tokens->length - 1];
		terminate_unexpected_end_of_file(this->file, last->line, last->column);
	}

	if(token->type != expected) {
		char buffer[4096];
		sprintf(buffer, "Unexpected token '%s'. Expected %s", lmk_str_toCString(token->value), errorMessage);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// You can return the token->
	return token;
}

void lmk_parser_parseEndOfStatement(LmkParser* this) {
	lmk_parser_eat(this, TokenSemicolon, "a semicolon ';' that represents the end of this statement");
}

LmkToken* lmk_parser_peek(LmkParser* this, size_t ahead) {
	if((this->tokens->cursor + ahead) > this->tokens->length || (this->tokens->cursor + ahead) < 0) {
		LmkToken* last = this->tokens->raw[this->tokens->length - 1];
		terminate_unexpected_end_of_file(this->file, last->line, last->column);
	}

	return this->tokens->raw[this->tokens->cursor + ahead];
}

uint32_t get_matching_operator(TokenType token_type) {
	switch(token_type) {
		case TokenPlus: {
			return LmkAstOp_Addition;
		}
		
		case TokenMinus: {
			return LmkAstOp_Subtract;
		}

		case TokenDivide: {
			return LmkAstOp_Divide;
		}
		
		case TokenDivideFloor: {
			return LmkAstOp_DivideFloor;
		}

		case TokenMultiply: {
			return LmkAstOp_Multiply;
		}
		
		case TokenPow: {
			return LmkAstOp_RaiseToPower;
		}

		case TokenModulus: {
			return LmkAstOp_Modulo;
		}


		// Now... for logical operators.
		case TokenLogicalAnd: {
			return LmkAstOp_ConditionalAnd;
		}

		case TokenLogicalOr: {
			return LmkAstOp_ConditionalOr;
		}

		case TokenLogicalEquals: {
			return LmkAstOp_Equals;
		}

		case TokenLogicalNot: {
			return LmkAstOp_NotEquals;
		}

		case TokenGreater: {
			return LmkAstOp_Greater;
		}

		case TokenGreaterOrEqual: {
			return LmkAstOp_GreaterOrEqual;
		}

		case TokenLesser: {
			return LmkAstOp_Lesser;
		}

		case TokenLesserOrEqual: {
			return LmkAstOp_LesserOrEqual;
		}

		case TokenInstanceOf: {
			return LmkAstOp_InstanceOf;
		}



		// Now, onto bitwise operation.
		case TokenBitwiseAnd: {
			return LmkAstOp_And;
		}

		case TokenBitwiseLShift: {
			return LmkAstOp_LeftShift;
		}

		case TokenBitwiseOr: {
			return LmkAstOp_Or;
		}

		case TokenBitwiseRShift: {
			return LmkAstOp_RightShift;
		}

		case TokenBitwiseXor: {
			return LmkAstOp_Xor;
		}

		case TokenNot: {
			return LmkAstOp_Not;
		}

		case TokenAs: {
			return LmkAstOp_Typecast;
		}

		default: {
			return LmkAstOp_None;
		}
	}
}

LmkAst* lmk_parser_getParentOrNamespace(LmkParser* this, LmkAst* ast) {
	LmkAst* parent = ast;
	LmkToken* token = lmk_parser_peek(this, 0);

	// While this is outside of it.
	while(parent->type != LmkAstType_Namespace 
		&& parent->type != LmkAstType_AttributeDefinition && parent->type != LmkAstType_EnumDeclaration
		&& parent->type != LmkAstType_ClassDefinition && parent->type != LmkAstType_BaseDefinition) {
		// Advance first.
		LmkAst* old = parent;
		parent = parent->context;

		// If this is not defined...
		if (is_undefined(parent)) {
			printf("Cause: %s\n", lmk_ast_toString(old)->raw);
			__lmkPrintError(this->file, "Broken this badly because couldn't find parent namespace. Probably need to link all ASTs to their contexts.", token->line, token->column, true);
		}
	}

	// Return what you found.
	return parent;
}

LmkAst* lmk_getParentClass(LmkParser* this, LmkAst* ast) {
	LmkAst* parent = ast;
	LmkToken* token = lmk_parser_peek(this, 0);

	// While this is outside of it.
	while(
		parent->type != LmkAstType_ClassDefinition && parent->type != LmkAstType_BaseDefinition 
		&& parent->type != LmkAstType_AttributeDefinition && parent->type != LmkAstType_EnumDeclaration
	) {
		// Advance first.
		parent = parent->context;

		// If this is not defined...
		if (is_undefined(parent)) {
			__lmkPrintError(this->file, "Broken this badly.", token->line, token->column, true);
		}
	}

	return parent;
}

LmkAst* lmk_getParentNamespace(LmkParser* this, LmkAst* ast) {
	LmkAst* parent = ast;
	LmkToken* token = lmk_parser_peek(this, 0);

	// While this is outside of it.
	while(parent->type != LmkAstType_Namespace) {
		// Advance first.
		LmkAst* old = parent;
		parent = parent->context;

		// If this is not defined...
		if (is_undefined(parent)) {
			printf("Cause: %s", lmk_ast_toString(old)->raw);
			__lmkPrintError(this->file, "Broken this badly because couldn't find parent namespace. Probably need to link all ASTs to their contexts.", token->line, token->column, true);
		}
	}

	return parent;
}

__LmkModifiers lmk_getModifiersInNamespace(LmkParser* this, boolean throws) {
	// First, we define our returned value.
	__LmkModifiers mods;
	mods.flags = 0;
	mods.scope = 0;

	// Second, we define the variables we use to keep track
	boolean foundNamespaceScope = false;
	boolean foundLocationScope = false;
	LmkToken* token = lmk_parser_peek(this, 0); // The token we are taking as our first one.

	// While the token is effectively a modifier...
	while(lmk_is_modifier_for_symbol(token)) {
		// First, eat this, whatever type it is.
		token = lmk_parser_eat(this, token->type, "??");

		// If this is a namespace level scope..
		if(token->type == TokenScopeNamespace) {
			// If this is the declared modifier.
			if(str_equals(token->value, "__declared")) {
				// If this already has some scope...
				if(foundNamespaceScope) {
					__lmkPrintError(this->file, "Duplicate namespace level access specifier on a single symbol. One symbol can only have one namespace-level access specifier at a time.", token->line, token->column, true);
				}

				// Yeah, now confirm it does.
				mods.scope |= LmkAstScope_Declared;
			}

			// Then, this is probably the usage of the internal scope.
			else {
				// If this already has some scope...
				if(foundNamespaceScope) {
					__lmkPrintError(this->file, "Duplicate namespace level access specifier on a single symbol. One symbol can only have one namespace-level access specifier at a time.", token->line, token->column, true);
				}

				// Yeah, now confirm it does.
				mods.scope |= LmkAstScope_Internal;
			}
		}

		else if (token->type == TokenAsync) {
			if(mods.flags & LmkAstFlag_Async) {
				__lmkPrintError(this->file, "Duplicate use of the `async` keyword on a single entity. An asynchronous asynchronous function... I might just make that and even inside a thread in an update. Who knows?", token->line, token->column, true);
			}

			// Checking it out...
			token = lmk_parser_peek(this, 0);

			// This one....
			if(token->type == TokenMultiply) {
				lmk_parser_eat(this, TokenMultiply, "???");
				mods.flags |= LmkAstFlag_AsyncVoid;
			}

			else if(token->type == TokenPow) {
				lmk_parser_eat(this, TokenPow, "???");
				mods.flags |= LmkAstFlag_AsyncStream;
			}

			else {
				mods.flags |= LmkAstFlag_Async;
			}
		}

		else if(token->type == TokenUnsafe) {
			if(mods.flags & LmkAstFlag_Unsafe) {
				__lmkPrintError(this->file, "Duplicate use of the unsafe keyword on a single entity. I think we can all agree that this is kind of pointless?", token->line, token->column, true);
			}

			if(__compiler->warningLevel > LMK_LEVEL_WARNING_DEFAULT) {
				__lmkPrintWarning(this->file, "Unsafe operations are an easy way to introduce difficult to track bugs into your code because you are given the ability to do nearly anything you want. Landmark tries to provide as much safer abstractions for unsafe concepts as is possible. Refer to the documentation for resources just in case there is a way to do what you want that is very safe.", token->line, token->column);
			}

			// Now... we add the unsafe flag to this AST.
			mods.flags |= LmkAstFlag_Unsafe;
		}

		else if(token->type == TokenExternal) {
			if(foundLocationScope) {
				__lmkPrintError(this->file, "Duplicate use of a \"context of origin\" modifier on a symbol. Possibly already declared '__lmk_native' or 'foreign'.", token->line, token->column, true);
			}

			foundLocationScope = true;

			// Now flag it as external.
			mods.flags |= LmkAstFlag_External;
		}

		else if(token->type == TokenNative) {
			if(foundLocationScope) {
				__lmkPrintError(this->file, "Duplicate use of a \"context of origin\" modifier on a symbol. Possibly already declared 'foreign' or '__lmk_native'.", token->line, token->column, true);
			}

			foundLocationScope = true;

			// Now flag it as external.
			mods.flags |= LmkAstFlag_Native;
		}

		else {
			// If this should throw an error if it finds any other modifiers...
			if(throws) {
				__lmkPrintError(this->file, "Invalid use of a modifier. This is probably the usage of a class-level scope modifier in a namespace.", token->line, token->column, true);
			}

			// Get out of yourself because this is then probably a class level modifier.
			break;
		}


		// Look ahead to the next token when we are done.
		token = lmk_parser_peek(this, 0);
	}

	return mods;
}

__LmkModifiers lmk_getModifiersInClass(LmkParser* this) {
	// First, we define our returned value.
	__LmkModifiers mods;
	mods.flags = 0;
	mods.scope = 0;

	// Second, we define the variables we use to keep track
	boolean foundNamespaceScope = false;
	boolean foundLocationScope = false;

	// Have we found any class level scope?
	boolean foundScope = false;
	LmkToken* token = lmk_parser_peek(this, 0); // The token we are taking as our first one.

	// While the token is effectively a modifier...
	while(lmk_is_modifier_for_symbol(token)) {
		// First, eat this, whatever type it is.
		token = lmk_parser_eat(this, token->type, "??");

		// If this is a namespace level scope..
		if(token->type == TokenScopeNamespace) {
			// If this is the declared modifier.
			if(str_equals(token->value, "__declared")) {
				// If this already has some scope...
				if(foundNamespaceScope) {
					__lmkPrintError(this->file, "Duplicate namespace level access specifier on a single symbol. One symbol can only have one namespace-level access specifier at a time.", token->line, token->column, true);
				}

				// Yeah, now confirm it does.
				mods.scope |= LmkAstScope_Declared;
				foundNamespaceScope = true;
			}

			// Then, this is probably the usage of the internal scope.
			else {
				// If this already has some scope...
				if(foundNamespaceScope) {
					__lmkPrintError(this->file, "Duplicate namespace level access specifier on a single symbol. One symbol can only have one namespace-level access specifier at a time.", token->line, token->column, true);
				}

				// Yeah, now confirm it does.
				mods.scope |= LmkAstScope_Internal;
				foundNamespaceScope = true;
			}
		}

		else if (token->type == TokenAsync) {
			if(mods.flags & LmkAstFlag_Async) {
				__lmkPrintError(this->file, "Duplicate use of the `async` keyword on a single entity. An asynchronous asynchronous function... I might just make that and even inside a thread in an update. Who knows?", token->line, token->column, true);
			}

			// Fix this up.
			token = lmk_parser_peek(this, 0);

			// This one....
			if(token->type == TokenMultiply) {
				lmk_parser_eat(this, TokenMultiply, "???");
				mods.flags |= LmkAstFlag_AsyncVoid;
			}

			else if(token->type == TokenPow) {
				lmk_parser_eat(this, TokenPow, "???");
				mods.flags |= LmkAstFlag_AsyncStream;
			}

			else {
				mods.flags |= LmkAstFlag_Async;
			}
		}

		else if(token->type == TokenUnsafe) {
			if(mods.flags & LmkAstFlag_Unsafe) {
				__lmkPrintError(this->file, "Duplicate use of the unsafe keyword on a single entity. I think we can all agree that this is kind of pointless?", token->line, token->column, true);
			}

			if(__compiler->warningLevel > LMK_LEVEL_WARNING_DEFAULT) {
				__lmkPrintWarning(this->file, "Unsafe operations are an easy way to introduce difficult to track bugs into your code because you are given the ability to do nearly anything you want. Landmark tries to provide as much safer abstractions for unsafe concepts as is possible. Refer to the documentation for resources just in case there is a way to do what you want that is very safe.", token->line, token->column);
			}

			// Now... we add the unsafe flag to this AST.
			mods.flags |= LmkAstFlag_Unsafe;
		}

		else if(token->type == TokenExternal) {
			if(foundLocationScope) {
				__lmkPrintError(this->file, "Duplicate use of a \"context of origin\" modifier on a symbol. Possibly already declared '__lmk_native' or 'foreign'.", token->line, token->column, true);
			}

			foundLocationScope = true;

			// Now flag it as external.
			mods.flags |= LmkAstFlag_External;
		}

		else if(token->type == TokenNative) {
			if(foundLocationScope) {
				__lmkPrintError(this->file, "Duplicate use of a \"context of origin\" modifier on a symbol. Possibly already declared 'foreign' or '__lmk_native'.", token->line, token->column, true);
			}

			foundLocationScope = true;

			// Now flag it as external.
			mods.flags |= LmkAstFlag_Native;
		}

		else if(str_equals(token->value, "public")) {
			if(foundScope) {
				__lmkPrintError(this->file, "Duplicate utilization of a class-level scope modifier. Probably already declared 'exclusive', 'classified', or 'public'", token->line, token->column, true);
			}

			// Now we have found the scope.
			foundScope = true;

			// Make this public.
			mods.scope |= LmkAstScope_Public;
		}

		else if(str_equals(token->value, "exclusive")) {
			if(foundScope) {
				__lmkPrintError(this->file, "Duplicate utilization of a class-level scope modifier. Probably already declared 'public', 'classified', or 'exclusive'", token->line, token->column, true);
			}

			// Now we have found the scope.
			foundScope = true;

			// Make this private
			mods.scope |= LmkAstScope_Exclusive;
		}

		else if(str_equals(token->value, "classified")) {
			if(foundScope) {
				__lmkPrintError(this->file, "Duplicate utilization of a class-level scope modifier. Probably already declared 'public', 'exclusive', or 'classified'", token->line, token->column, true);
			}

			// Now we have found the scope.
			foundScope = true;

			// Make this private
			mods.scope |= LmkAstScope_Classified;
		}

		else if(str_equals(token->value, "static")) {
			if(mods.flags & LmkAstFlag_Static) {
				__lmkPrintError(this->file, "Duplicate utilization of the class-level modifier `static` on a single symbol. As interesting as it sounds, now you make me wonder what a 'static static' symbol would be like.", token->line, token->column, true);
			}

			// This is now static.
			mods.flags |= LmkAstFlag_Static; 
		}

		// Look ahead to the next token when we are done.
		token = lmk_parser_peek(this, 0);
	}

	return mods;
}

LmkAst* lmk_parser_parseTemplateDeclaration(LmkParser* this, LmkAst* context) {
	// First eat the less than symbol
	lmk_parser_eat(this, TokenLesser, "???? Lesser than in type templates ????");

	// Look to the next token
	LmkToken* token = lmk_parser_peek(this, 0);

	LmkAst* templateGroup = lmk_ast_init(LmkAstType_TemplateDefinition);
	templateGroup->line = token->line;
	templateGroup->column = token->column;
	templateGroup->children = lmk_vec_init(TypePointer);
	templateGroup->children->mutable = true;
	templateGroup->id = str_clone("$templateGroup");

	LmkString* uniqueID = lmk_str_init(null, true);
	lmk_str_push_char(uniqueID, '<');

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

		// Push the template identifier
		lmk_str_push(uniqueID, "$$");
		lmk_str_pushString(uniqueID, template->id);

		template->typeName = lmk_str_init("$$", true);
		lmk_str_pushString(template->typeName, template->id);
		template->dataType = template->typeName;

		if(token->type == TokenLogicalEquals) {
			// For the list of valid substitutions		
			template->lhs = lmk_ast_init(LmkAstType_TupleLiteral);
			template->lhs->children = lmk_vec_init(TypePointer);
			template->lhs->children->mutable = true;
			template->lhs->symbolType = LmkSymbolType_List;

			// First, eat the '==' token.
			lmk_parser_eat(this, TokenLogicalEquals, "??? Cause is '==' in while parsing template ???");
			lmk_parser_eat(this, TokenLParen, "left parenthesis '(' to indicate the beginning of the list of valid types for a template type substitution");

			// This is the current token we are looking at.
			token = lmk_parser_peek(this, 0);

			// While this is not the end of the valid substitutions
			while(token->type != TokenRParen) {
				// This seems fun to do.
				LmkAst* result = lmk_parser_parseTypeForDeclaration(this, context); // Find the base class that has that name

				// Now, we look for the base that has this identifier.
				if(is_not_undefined(result)) {
					lmk_vec_push(template->lhs->children, result);
				}

				// Look away at the end of this.
				token = lmk_parser_peek(this, 0);

				// If this is a comma
				if(token->type == TokenComma) {
					lmk_parser_eat(this, TokenComma, "?? Comma while parsing valid substitutions for template ??");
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
			template->rhs->children = lmk_vec_init(TypePointer);
			template->rhs->children->mutable = true;
			template->rhs->symbolType = LmkSymbolType_List;

			// First, eat the '==' token.
			lmk_parser_eat(this, TokenLogicalNot, "??? Cause is '!=' in while parsing template ???");
			lmk_parser_eat(this, TokenLParen, "left parenthesis '(' to indicate the beginning of the list of valid types for a template type substitution");

			// This is the current token we are looking at.
			token = lmk_parser_peek(this, 0);

			// While this is not the end of the valid substitutions
			while(token->type != TokenRParen) {
				// This seems fun to do.
				LmkAst* result = lmk_parser_parseTypeForDeclaration(this, context); // Find the base class that has that name

				// Now, we look for the base that has this identifier.
				if(is_not_undefined(result)) {
					lmk_vec_push(template->rhs->children, result);
				}

				// Look away at the end of this.
				token = lmk_parser_peek(this, 0);

				// If this is a comma
				if(token->type == TokenComma) {
					lmk_parser_eat(this, TokenComma, "?? Comma while parsing invalid substitutions for template ??");
					token = lmk_parser_peek(this, 0);
				}
			}

			// Eat the right parenthesis.
			lmk_parser_eat(this, TokenRParen, "?? Right Paren ??");

			// Advance this to keep the parser synchronized
			token = lmk_parser_peek(this, 0);
		}

		// If we can proceed.
		lmk_ast_addChild(templateGroup, template);
		token = lmk_parser_peek(this, 0); // Look towards what comes next.

		// If this is a comma
		if(token->type == TokenComma) {
			lmk_str_push(uniqueID, ", ");
			lmk_parser_eat(this, TokenComma, "??? Eat the Comma for function template ???");
			token = lmk_parser_peek(this, 0); // Move forward so we can parse this correctly
		}
	}

	// First eat the greater than symbol
 	lmk_parser_eat(this, TokenGreater, "???? Greater than in type templates ????");
	lmk_str_push_char(uniqueID, '>'); // Push  this at the end.

	// This is what we need.
	templateGroup->raw = uniqueID;

	// Return this template group
	return templateGroup; // This is the template you are to use.
}

LmkAst* lmk_parser_substituteForTemplate(LmkParser* this, LmkAst* context, LmkAst* originalSymbol, LmkAst* template) {
	// Make the cursor 0 first..
	int cursor = 0;
	LmkToken* token = lmk_parser_peek(this, 0);

	// Let's work on this...
	LmkAst* substitute = lmk_vec_itemAt(template->children, cursor);
	LmkAst* original = lmk_vec_itemAt(originalSymbol->template->children, cursor++);

	LmkAst* modifiedSymbol = originalSymbol;

	// While substitute remains something defined...
	while(is_not_undefined(substitute) && is_not_undefined(original)) {
		// If this substitution must match one of these entries
		if(is_not_undefined(original->lhs)) {
			LmkAst* valid = lmk_vec_next(original->lhs->children);

			// Does this substitution match anything we penned down?
			boolean matches = false;

			// While this is not undefined.
			while(is_not_undefined(valid)) {
				// If this is a class...
				if(valid->typeClass->type == LmkAstType_ClassDefinition && lmk_str_equals(substitute->dataType, valid->dataType)) {
					matches = true;
					original->lhs->children->cursor = 0;
					break;
				}

				// If this is a base and the implementation is not undefined in this class... retreat.
				if(valid->typeClass->type == LmkAstType_BaseDefinition && is_not_undefined(lmk_parser_classImplements(substitute, valid->id))) {
					matches = true;
					original->lhs->children->cursor = 0;
					break;
				}

				// This is fair enough.
				valid = lmk_vec_next(original->lhs->children);
			}

			if(!matches) {
				char buffer[2048];
				sprintf(buffer, "The substitution '%s' is not valid for the template type '%s'. The implementation does not meet the substitution requirements.", lmk_str_toCString(substitute->dataType), lmk_str_toCString(original->id));
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// Reset the cursor.
			original->lhs->children->cursor = 0;
		}

		// Now if there is anything specifically we do not wish to allow
		if(is_not_undefined(original->rhs)) {
			LmkAst* invalid = lmk_vec_next(original->rhs->children);

			// While this is not undefined.
			while(is_not_undefined(invalid)) {
				// If this is a class...
				if(invalid->typeClass->type == LmkAstType_ClassDefinition && lmk_str_equals(substitute->dataType, invalid->dataType)) {
					char buffer[2048];
					sprintf(buffer, "The substitution '%s' is not valid for the template type '%s'. It is disallowed by the definition of this template type.", lmk_str_toCString(substitute->dataType), lmk_str_toCString(original->id));
					__lmkPrintError(this->file, buffer, token->line, token->column, true);
				}

				// If this is a base and the implementation is not undefined in this class... retreat.
				if(invalid->typeClass->type == LmkAstType_BaseDefinition && is_not_undefined(lmk_parser_classImplements(substitute, invalid->id))) {
					char buffer[2048];
					sprintf(buffer, "The substitution '%s' is not valid for the template type '%s'. It is disallowed by the definition of this template type.", lmk_str_toCString(substitute->dataType), lmk_str_toCString(original->id));
					__lmkPrintError(this->file, buffer, token->line, token->column, true);
				}

				// This is fair enough.
				invalid = lmk_vec_next(original->rhs->children);
			}

			// Reset the cursor.
			original->rhs->children->cursor = 0;
		}

		// We incrementally change the contents of each generic mapping.
		LmkAst* t = modifiedSymbol->template;
		modifiedSymbol = lmk_parser_parseTemplateSubstitution(modifiedSymbol, original->id, substitute);
		modifiedSymbol->template = t;

		if(template->children->cursor == 1) {
			modifiedSymbol->unsatisfiedTemplates = template->unsatisfiedTemplates;
		}

		// Then this is fair enough
		if(substitute->type != LmkAstType_TypeIdentifier) {
			modifiedSymbol->unsatisfiedTemplates--; // Reduce this by 1.
		}

		// Advance the both of them...
		substitute = lmk_vec_itemAt(template->children, cursor);
		original = lmk_vec_itemAt(modifiedSymbol->template->children, cursor++);
	}

	// Now... add this to your parent after cloning it.
	modifiedSymbol->context->children->mutable = true; // Make this mutable first.
	lmk_ast_addChild(originalSymbol->context, modifiedSymbol);

	// Iterate over each element in the class... if it is a class.
	if(modifiedSymbol->type == LmkAstType_ClassDefinition) {
		cursor = 0;
		LmkAst* child = lmk_vec_itemAt(modifiedSymbol->children, cursor++);

		while(is_not_undefined(child)) {
			// If this is a constructor...
			if(child->type == LmkAstType_FunctionDeclaration && child->symbolType == LmkSymbolType_ClassField) {
				//! The data type of a constructor function SHOULD be changed to the modified class to not break the invocations.
				child->typeClass = modifiedSymbol;
				lmk_table_insert(__compiler->symbolTable, child->alias, TypeString, (LmkMapValue) {.as_ref = child->alias});
			}

			child = lmk_vec_itemAt(modifiedSymbol->children, cursor++);
		}
	}

	else {
		lmk_table_insert(__compiler->symbolTable, modifiedSymbol->alias, TypeString, (LmkMapValue) {.as_ref = modifiedSymbol->alias});
	}

	// Update the template of this type.
	modifiedSymbol->template = template;
	modifiedSymbol->unsatisfiedTemplates = template->unsatisfiedTemplates;
	template->children->cursor = 0;

	// Return the symbol we modified.
	return modifiedSymbol;
}

LmkAst* lmk_parser_parseTemplateSubstitution(LmkAst* context, LmkString* name, LmkAst* substitution) {
	// First, perform a shallow copy.
	LmkAst* ast = lmk_ast_copy(context);

	// First, iron this out.		
	LmkString* needle = lmk_str_init("$$", true);
	lmk_str_pushString(needle, name);

	// If this has a template...
	if (is_not_undefined(context->template)) {
		// Then reset it.
		int cursor = 0;

		// First, create a shallow copy of the initial template.
		ast->template = lmk_ast_copy(context->template);
		ast->template->children = lmk_vec_init(TypePointer);
		ast->template->children->mutable = true;
		ast->template->raw = lmk_str_cloneString(context->template->raw);

		// Moving forward...
		LmkAst* child = lmk_vec_itemAt(context->template->children, cursor++);

		// If this is not undefined and it has what we are looking for....
		if(lmk_str_contains(ast->template->raw, needle)) {
			lmk_str_replace(ast->template->raw, needle, substitution->dataType);
		}

		// While there is something to consume.
		while(is_not_undefined(child)) {
			if(lmk_str_equals(child->id, name)) {
				// Copy this first...
				child = lmk_ast_copy(child);
				lmk_str_replace(child->id, name, substitution->dataType);
			}

			lmk_vec_push(ast->template->children, child);
			child = lmk_vec_itemAt(context->template->children, cursor++);
		}

		// Restore the cursor
		ast->template->children->cursor = 0;
	}

	if (is_not_undefined(context->dependencies)) {
		// Keep the old state of the cursor here....
		size_t former = context->dependencies->cursor;
		context->dependencies->cursor = 0;

		ast->dependencies = lmk_vec_init(context->dependencies->type);
		ast->dependencies->mutable = true;

		// Now... we want to deep copy each dependency and then substitute when we find them.
		LmkAst* dependency = lmk_vec_next(context->dependencies);

		// While there is still a child.
		while(is_not_undefined(dependency)) {
			if(is_not_undefined(dependency->template)) {
				lmk_vec_push(ast->dependencies, lmk_parser_parseTemplateSubstitution(dependency, name, substitution));
			}

			else {
				lmk_vec_push(ast->dependencies, dependency);
			}

			dependency = lmk_vec_next(context->dependencies);
		}

		// Rewind this to rectify all the BS we are seeing.
		context->dependencies->cursor = former;
	}

	// If this has children...
	if (is_not_undefined(context->children)) {
		// Keep the old state of the cursor here....
		size_t former = context->children->cursor;
		context->children->cursor = 0;

		ast->children = lmk_vec_init(context->type);
		ast->children->mutable = true;

		// Now... we want to deep copy each one in here and swap.
		LmkAst* child = lmk_vec_next(context->children);

		// While there is still a child.
		while(is_not_undefined(child)) {
			lmk_vec_push(ast->children, lmk_parser_parseTemplateSubstitution(child, name, substitution));
			child = lmk_vec_next(context->children);
		}

		// Rewind this to rectify all the BS we are seeing.
		context->children->cursor = former;
	}

	if (is_not_undefined(context->lhs)) {
		// Just directly replace everything inside of this...
		ast->lhs = lmk_parser_parseTemplateSubstitution(context->lhs, name, substitution);
	}

	if (is_not_undefined(context->rhs)) {
		ast->rhs = lmk_parser_parseTemplateSubstitution(context->rhs, name, substitution);
	}

	// Now... to handle this one in itself.
	if(context->type == LmkAstType_TypeIdentifier) {
		printf("\n\nFound that Odd Case!!! WTF {{\n'%s'}}\n\n", lmk_str_toCString(lmk_ast_toString(context)));
	}

	if(is_not_undefined(context->typeClass)) {
		if(context->typeClass->type == LmkAstType_TypeIdentifier && (lmk_str_equals(context->typeClass->id, name) || lmk_str_equals(context->typeClass->id, needle))) {
			ast->typeClass = substitution->typeClass;
			ast->typeName = substitution->typeName;
			ast->dataType = substitution->dataType;			
		}

		else if(lmk_str_contains(ast->dataType, needle)) {	
			// Do this.
			ast->dataType = lmk_str_cloneString(ast->dataType);
			lmk_str_replace(ast->dataType, needle, substitution->dataType);
		}
	}

	if (is_not_undefined(ast->id) && lmk_str_contains(ast->id, needle))  {
		// Perform the necessary string replacements.
		lmk_str_replace(ast->id, needle, substitution->dataType);
	}

	if (is_not_undefined(ast->alias) && lmk_str_contains(ast->alias, needle)) {
		lmk_str_replace(ast->alias, needle, substitution->dataType);
	}

	// If this is not undefined and it has what we are looking for....
	if(is_not_undefined(ast->raw) && lmk_str_contains(ast->raw, needle)) {
		lmk_str_replace(ast->raw, needle, substitution->dataType);
	}

	return ast;
}
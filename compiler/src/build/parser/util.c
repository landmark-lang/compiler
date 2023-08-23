#include <lmc/parser.h>
#include <lmc/build.h>
#include <lmk/console.h>


void terminate_unexpected_end_of_file(char* path, size_t line, size_t column) {
	__lmkPrintError(path, "Unexpected end of file", line, column, true);
}

boolean lmk_is_modifier_for_symbol(LmkToken* token) {
	return token->type == TokenScopeClass || token->type == TokenScopeNamespace 
		|| token->type == TokenUnsafe || token->type == TokenExternal 
		|| token->type == TokenNative || token->type == TokenStatic;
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
	  || token->type == TokenAssignWhenNull;
}

char* lmk_getTypeName(LmkParser* this, LmkString* value) {
	// If this is a function type...
	if(str_equals(value, "function")) {
		return "std::types::method::function";
	}

	else if(str_equals(value, "runnable")) {
		return "std::types::method::runnable";
	}

	else if(str_equals(value, "boolean")) {
		return "std::types::base::boolean";
	}

	else if(str_equals(value, "byte")) {
		return "std::types::integer::int<8>";
	}

	else if(str_equals(value, "int")) {
		return "std::types::integer::int<64>";
	}

	/*else if(str_equals(value, "long")) {
		return "std::types::integer::int<128>";
	}*/

	/*else if(str_equals(value, "very_long")) {
		return "std::types::integer::int<256>";
	}*/

	else if(str_equals(value, "float")) {
		return "std::types::decimal::float<64>";
	}

	/*else if(str_equals(value, "very_precise")) {
		return "std::types::decimal::float<256>";
	}*/

	else if(str_equals(value, "string")) {
		return "std::types::strings::string";
	}

	else if(str_equals(value, "any")) {
		return "std::types::any::any";
	}

	else if(str_equals(value, "arena_i")) {
		return "std::memory::arena_i";	
	}

	else if(str_equals(value, "pointer_i")) {
		return "std::memory::pointer";
	}

	else if(str_equals(value, "array")) {
		return "std::types::array::array";
	}

	else if(str_equals(value, "box")) {
		return "std::types::base::box";
	}

	// If this is a primitive type and it is still not covered, it is more than likely a reserved keyword.
	else {
		return "std::types::base::object_i";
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

// We first start from there.
LmkAst* lmk_parser_getSymbolById(LmkParser* this, LmkAst* ns, LmkString* name) {
	LmkAst* ast = lmk_ast_getSymbolById(ns, name);

	// If we found it in this namespace...
	if(is_not_undefined(ast)) {
		return ast; // Return it as is.
	}

	// This is what we do.
	LmkAst* namespace = lmk_vec_next(&this->imports);

	// While there are still imports left.
	while(is_not_undefined(namespace)) {
		if(namespace->type != LmkAstType_Namespace) {
			// If this just happens to be what we are looking for....
			if(lmk_str_equals(namespace->id, name)) {
				this->imports.cursor = 0;
				return namespace; // Return it. It might have been imported individually.
			}

			// We move forward.
			namespace = lmk_vec_next(&this->imports);
			continue; // We move forward if this is not a namespace.
		}

		ast = lmk_ast_getSymbolById(namespace, name);

		// If we find it in this namespace... return it.
		if(is_not_undefined(ast)) {
			this->imports.cursor = 0;
			return ast;
		}

		// We move forward.
		namespace = lmk_vec_next(&this->imports);
	}

	// Return null
	this->imports.cursor = 0;
	return null;
}

LmkAst* lmk_getClassDeclaration(LmkParser* this, LmkString* name) {
	// If we have not found it so far, then it does not exist.
	return null;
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

	if(is_undefined(token)) {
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
	if((this->tokens->cursor + ahead) > this->tokens->length) {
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

		case TokenWhenNull: {
			return LmkAstOp_TernaryWhenNull;
		}

		default: {
			return LmkAstOp_None;
		}
	}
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
	// First, get the namespace level modifiers for this field or class method.
	__LmkModifiers mods = lmk_getModifiersInNamespace(this, false);

	// Have we found any class level scope?
	boolean foundScope = false;

	// The token to start parsing from
	LmkToken* token = lmk_parser_peek(this, 0); // The token we are taking as our first one.

	// We might have a few more class level modifiers in the future so this is fair enough.
	while(lmk_is_modifier_for_symbol(token)) {
		// Eat whatever is there.
		token = lmk_parser_eat(this, token->type, "??");

		if(str_equals(token->value, "public")) {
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

		// Move forward by a single token.
		token = lmk_parser_peek(this, 0);
	}

	// If we have not found any class-level scopes...
	if(!foundScope) {
		mods.scope |= LmkAstScope_Exclusive; // It shall default to exclusive.
	}

	return mods;
}

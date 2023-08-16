#include <lmc/lexer.h>
#include <lmc/parser.h>
#include <lmk/console.h>
#include <lmk/fs.h>
#include <lmc/build.h>

typedef struct __LMK__MODIFIERS {
	uint32_t scope;
	uint32_t flags;
}	__LmkModifiers;

inline void terminate_unexpected_end_of_file(char* path, size_t line, size_t column) {
	__lmkPrintError(path, "Unexpected end of file", line, column, true);
}

void lmk_parser_terminateUnexpectedTokenInNamespace(char* path, LmkToken* token) {
	char buffer[4096];
	sprintf(buffer, "Unexpected token '%s' in a namespace body. Expected a function, class, base, attribute, runnable, or variable declaration; or an include type statement.", token->value);
	__lmkPrintError(path, buffer, token->line, token->column, true);
}

LmkParser* lmk_parser_init(Vec(LmkToken*)* tokens, char* entry, char* root, LmkPackageManifest* manifest) {
	LmkParser* parser = calloc(1, sizeof(LmkParser));
	parser->file = str_clone(entry);
	parser->manifest = manifest;
	parser->root = str_clone(root);
	parser->tokens = tokens;

	// Set up the import jobs
	parser->importJobs.disposableItems = true;
	parser->importJobs.mutable = true;
	parser->importJobs.single = sizeof(void*);
	parser->importJobs.size = 4;
	parser->importJobs.type = Pointer;
	parser->importJobs.raw = calloc(4, sizeof(void*));

	// Set up the imports
	parser->imports.disposableItems = false;
	parser->imports.mutable = true;
	parser->imports.single = sizeof(void*);
	parser->imports.size = 4;
	parser->imports.type = Pointer;
	parser->imports.raw = calloc(4, sizeof(void*));

	// Set up the token vector
	tokens->cursor = 0;
	tokens->mutable = false;

	// Return this parser
	return parser;
}

void lmk_parser_dealloc(LmkParser* this) {
	// Deallocate the import job vector
	char* next = lmk_vec_next(&this->importJobs);
	while(is_not_undefined(next)) {
		free(next);
		next = lmk_vec_next(&this->importJobs);
	}

	free(this->importJobs.raw);

	// Deallocate the import vector too
	LmkAst* import = lmk_vec_next(&this->imports);
	while(is_not_undefined(import)) {
		lmk_ast_dealloc(import);
		next = lmk_vec_next(&this->imports);
	}

	// Free this up
	free(this->imports.raw);

	if(is_not_undefined(this->tokens)) {
		// Deallocate the list of tokens associated with this parser.
		lmk_vec_dealloc(this->tokens);
	}

	// Deallocate the manifest file
	lmk_manifest_dealloc(this->manifest);

	// Deallocate the strings inside of this
	free(this->file); 
	free(this->root);

	// These are undefined now.
	free(this);
	this = undefined;
}

inline char* get_lmk_root(LmkParser* this) {
	LmkString* path = lmk_str_init(__executablePath, true);
	size_t ending = lmk_str_lastIndexOf(path, "/bin/lmc");

	// This is our root.
	char* root = lmk_str_substring(path, 0, ending);

	// Now we can return this.
	lmk_str_dealloc(path);
	return root;
}

inline char* get_lib_path(LmkParser* this) {
	char* _root = get_lmk_root(this);
	LmkString* root =  lmk_str_init(_root, true);
	
	lmk_str_push(root, "/lib");
	char* here = str_clone(root->raw);

	// Deallocate this one.
	lmk_str_dealloc(root);
	free(_root);
	return here;
}

inline char* get_std_path(LmkParser* this) {
	char* _root = get_lmk_root(this);
	LmkString* root =  lmk_str_init(_root, true);
	
	lmk_str_push(root, "/std");
	char* here = str_clone(root->raw);

	// Deallocate this one.
	lmk_str_dealloc(root);
	free(_root);
	return here;
}

inline char* get_self_path(LmkParser* this) {
	return this->root;
}

boolean lmk_is_modifier_for_symbol(LmkToken* token) {
	return token->type == TokenScopeClass || token->type == TokenScopeNamespace 
		|| token->type == TokenUnsafe || token->type == TokenExternal 
		|| token->type == TokenNative || token->type == TokenStatic;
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
			if(token->type & TokenUnsafe) {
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

/// This is a function used to check if a given operator is in fact an arithmetic operator.
boolean lmk_is_arithmetic_operator(LmkToken* token) {
	return token->type == TokenPlus || token->type == TokenMinus 
		|| token->type == TokenDivide || token->type == TokenDivideFloor 
		|| token->type == TokenMultiply || token->type == TokenPow 
		|| token->type == TokenModulus;
}

/// This is a function used to check if a given operator is in fact a bitwise operator.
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
	 token->type == TokenInstanceOf || token->type == TokenUses;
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

uint8_t lmk_getOperatorPrecedence(LmkToken* token) {
	switch(token->type) {
		// For the product type operators.
		case TokenAs:
		case TokenMultiply:
		case TokenDivide:
		case TokenModulus:
		case TokenDivideFloor:
		case TokenPow: {
			return 0;
		}

		// Now... the bitwise operators.
		case TokenBitwiseAnd:
		case TokenBitwiseLShift:
		case TokenBitwiseRShift:
		case TokenBitwiseXor:
		case TokenBitwiseOr: {
			return 1;
		}

		// Now... for the comparison operators.
		case TokenLogicalEquals:
		case TokenLogicalNot:
		case TokenGreater:
		case TokenGreaterOrEqual:
		case TokenLesser:
		case TokenLesserOrEqual: {
			return 2;
		}


		// Now... for the logical relationship operators.
		case TokenLogicalAnd:
		case TokenLogicalOr:
		case TokenInstanceOf:
		case TokenUses: {
			return 3;
		}

		// This is fair enough.
		case TokenPlus:
		case TokenMinus: {
			return 4;
		}

		default: {
			return 99;
		}
	}
}

char* lmk_getTypeName(LmkParser* this, char* value) {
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

	else if(str_equals(value, "long")) {
		return "std::types::integer::int<128>";
	}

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
	if(str_equals_any(token->value, (char*[]){"very_long", "very_precise"}, 2)) {
		__lmkPrintError(this->file, "Found use of a reserved keyword. This is a keyword that is not yet implemented by the Landmark development team. You would know in the future when it is however implemented.", token->line, token->column, true);
		return "$reserved";
	}

	else {
		return lmk_getTypeName(this, token->value);
	}
}

// We first start from there.
LmkAst* lmk_parser_getSymbolById(LmkParser* this, LmkAst* ast, char* name) {
	return lmk_ast_getSymbolById(ast, name);
}

LmkAst* lmk_getClassDeclaration(LmkParser* this, char* name) {
	// If we have not found it so far, then it does not exist.
	return null;
}

void lmk_setAliasFromContext(LmkParser* this, LmkAst* context, LmkAst* symbol) {
	// First, set up the value for this.
	LmkString* value = lmk_str_init(null, true);

	// Push the alias of the namespace first.
	lmk_str_push(value, context->alias);

	// If this comes from a class-like structure and the symbol is not static
	if((context-> type == LmkAstType_ClassDefinition || context->type == LmkAstType_AttributeDefinition ||
		context->type == LmkAstType_BaseDefinition) && !(symbol->flags & LmkAstFlag_Static)) {
		lmk_str_push(value, "."); // Push the distance first.	
	}

	else if(context->type == LmkAstType_FunctionDeclaration) {
		lmk_str_push(value, "@"); // Push the distance first.
	}

	else {
		lmk_str_push(value, "::"); // Push the distance first.
	}

	lmk_str_push(value, symbol->id); // Push the identifier next.

	// This is now the alias for this symbol.
	symbol->alias = str_clone(value->raw);

	// For cleanup.
	lmk_str_dealloc(value);
}

LmkAst* lmk_parseVariableDeclaration(LmkParser* this, LmkAst* context) {
	// First off, eat the variable declaration.
	lmk_parser_eat(this, TokenLet, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to parse let token.");

	// Now, for the next token in the token stream...
	LmkToken* token = lmk_parser_peek(this, 0); 

	// This is a variable declaration.
	LmkAst* ast = lmk_ast_init(LmkAstType_VariableDeclaration);
	ast->line = token->line;
	ast->column = token->column;

	// If the next token is a final modifier...
	if(token->type == TokenFinal) {
		lmk_parser_eat(this, TokenFinal, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat the `final` token.");
		ast->flags |= LmkAstFlag_Final; // This is now final.
		token = lmk_parser_peek(this, 0); // Look ahead again.
	}

	// If the next token is the mutable modifier.
	if(token->type == TokenMutable) {
		lmk_parser_eat(this, TokenMutable, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat the `mut` token.");
		ast->flags |= LmkAstFlag_Mutable; // This is now mutable.
		token = lmk_parser_peek(this, 0); // Look ahead again.
	}

	// Fair enough.
	token = lmk_parser_eat(this, TokenIdentifier, "an identifier to accompany this let expression");
	ast->id = str_clone(token->value); // Yeah, this is fair enough as our identifier.

	// The data type of this variable.
	char* typeName = null;
	char* dataType = null;
	LmkAst* typeClass = null; // Well... the class that represents the type of this variable.

	// Now, for the stuff that has to do with inline assignments.
	uint32_t op = 0;
	LmkAst* rhs = null;

	// Move to the next token.
	token = lmk_parser_peek(this, 0); // Look ahead by this much.

	// If the next token is a colon
	if(token->type == TokenColon) {
		// First, eat the colon token.
		lmk_parser_eat(this, TokenColon, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat the `:` token.");

		// Next, move forward by one token, again.
		token = lmk_parser_peek(this, 0);

		// Assign the typename nonetheless
		typeName = str_clone(lmk_getTypenameFromToken(this, token)); // This is the typename nonetheless
		typeClass = lmk_getClassDeclaration(this, token->value); // Get the class denoted by the type name.

		// If the next token is a primitive type.
		if(token->type == TokenPrimitiveType) { // If this is a primitive type.
			token = lmk_parser_eat(this, TokenPrimitiveType, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat a token that denotes a primitive type.");
			dataType = str_clone(lmk_getTypenameFromToken(this, token));
		}

		// TODO: Parse for method as a type.
		else if(token->type == TokenFunction || token->type == TokenRunnable) {
		
		}

		else {
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier of a class that denotes a type");
			dataType = str_clone(token->value); // We do not do any lookups yet.
		}

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);
	}

	// Now to parse any right hand assignment expressions...
	if(token->type == TokenAssignEqual) {
		// Eat the assignment operator token.
		lmk_parser_eat(this, TokenAssignEqual, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat a '=' token.");

		// This is now an inline assignment operation.
		op = LmkAstOp_InlineAssign;

		// Move the token forward.
		token = lmk_parser_peek(this, 0);

		// This is what the rhs is.
		rhs = lmk_parser_parseStatement(this, context, false);

		// If this is null
		if(is_undefined(rhs)) {
			__lmkPrintError(this->file, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). RHS of assignment operation returned an undefined pointer.", token->line, token->column, true);
		}

		// Now, if this already has an assigned data type...
		if(is_not_undefined(typeClass)) {
			goto bailout;
		}

		// If this is an expression.
		dataType = str_clone(rhs->dataType);
		typeName = str_clone(rhs->typeName);
		typeClass = rhs->typeClass;
	}

	// Now, before returning...
	bailout:if(context->type == LmkAstType_Namespace) {
		// Assign a  new alias for this variable from the context of the namespace.
		lmk_setAliasFromContext(this, context, ast);
	}

	// Assign the data type, typename, operator, and type class to the abstract syntax tree.
	ast->dataType = dataType;
	ast->op = op;
	ast->context = context;
	ast->typeName = typeName;
	ast->typeClass = typeClass;
	ast->rhs = rhs;

	// Now, you can return the abstract syntax tree.
	lmk_parser_parseEndOfStatement(this);
	return ast;
}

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
	ast->lhs->id = "$functionParams";
	ast->lhs->context = ast;
	ast->lhs->children = lmk_vec_init(Pointer);
	ast->lhs->children->mutable = true;

	// After eating the type of function... what comes next logically is the identifier of the function.
	token = lmk_parser_eat(this, TokenIdentifier, "a valid Landmark identifier which represents the name of this function");

	// If we made it this far...
	char* typeName = null;
	char* dataType = null;
	LmkAst* typeClass = null;

	// The fullname of the function that we use to keep track of overrides
	LmkString* uniqueID = lmk_str_init(token->value, true);
	lmk_str_push_char(uniqueID, '('); // Push the opening parenthesis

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
		param->id = str_clone(token->value);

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
		char* typeName = str_clone(lmk_getTypenameFromToken(this, token)); // This is the typename nonetheless
		LmkAst* typeClass = lmk_getClassDeclaration(this, token->value); // Get the class denoted by the type name.
		char* dataType = null;

		// If the next token is a primitive type.
		if(token->type == TokenPrimitiveType) { // If this is a primitive type.
			token = lmk_parser_eat(this, TokenPrimitiveType, "ERROR in lmk_parseFunctionDeclaration(LmkParser *, LmkAst *). Failed to eat a token that denotes a primitive type.");
			dataType = str_clone(lmk_getTypenameFromToken(this, token));
		}

		// TODO: Parse for method as a type.
		else if(token->type == TokenFunction || token->type == TokenRunnable) {
		
		}

		else {
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier of a class that denotes a type");
			dataType = str_clone(token->value); // We do not do any lookups yet.
		}

		// Append these types to the parameter...
		param->dataType = dataType;
		param->typeName = typeName;
		param->typeClass = typeClass;

		// Append the right type to the uniqueID.
		lmk_str_push(uniqueID, dataType);

		// Move the token forward once more.
		token = lmk_parser_peek(this, 0);

		// If we find a comma...
		if(token->type == TokenComma) {
			// Push the comma too.
			lmk_str_push(uniqueID, ",");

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
	ast->id = str_clone(uniqueID->raw);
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

	// Now, just in case this function declaration has a type annotation...
	if(token->type == TokenColon) {
		// Eat the colon first.
		lmk_parser_eat(this, TokenColon, "????");

		// Advance past the 
		token = lmk_parser_peek(this, 0);

		// Assign the typename nonetheless
		typeName = str_clone(lmk_getTypenameFromToken(this, token)); // This is the typename nonetheless
		typeClass = lmk_getClassDeclaration(this, token->value); // Get the class denoted by the type name.

		// If the next token is a primitive type.
		if(token->type == TokenPrimitiveType) { // If this is a primitive type.
			token = lmk_parser_eat(this, TokenPrimitiveType, "ERROR in lmk_parseVariableDeclaration(LmkParser *, LmkAst *). Failed to eat a token that denotes a primitive type.");
			dataType = str_clone(lmk_getTypenameFromToken(this, token));
		}

		else {
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier of a class that denotes a type");
			dataType = str_clone(token->value); // We do not do any lookups yet.
		}
	}

	else {
		typeName = str_clone(lmk_getTypeName(this, async ? "runnable" : "function"));
		dataType = str_clone(typeName);
		typeClass = lmk_getClassDeclaration(this, async ? "runnable" : "function");
	}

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

	// Assign the data type and things like that.
	ast->dataType = dataType;
	ast->typeName = typeName;
	ast->typeClass = typeClass;

	// Deallocate the string.
	lmk_str_dealloc(uniqueID);

	// This is fair enough
	return ast;
}

LmkAst* lmk_parseStatementInFunction(LmkParser* this, LmkAst* function) {
	// Get the token at the top.
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this is an if expression
	if(token->type == TokenIf) {

	}

	else if(token->type == TokenLet) {
		// Parse the statement...
		LmkAst* ast = lmk_parseVariableDeclaration(this, function);

		// Parse the end of the statement.
		lmk_parser_parseEndOfStatement(this);

		// Return the abstract syntax tree.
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

LmkAst* lmk_parser_getImport(LmkParser* this, char* name) {
	for(LmkAst* current = lmk_vec_next(&this->imports); is_not_undefined(current); current = lmk_vec_next(&this->imports)) {
		if(str_equals_any(name, (char*[]){ current->id, current->alias }, 2)) {
			this->imports.cursor = 0; // This is the cursor
			return current;
		}
	}

	this->imports.cursor = 0; // Reset the cursor.
	return null;
}

boolean lmk_parser_hasImport(LmkParser* this, char* name) {
	return lmk_parser_getImport(this, name) != null;
}

boolean lmk_parser_addImport(LmkParser* this, char* name, LmkAst* symbol) {
	// If this already has this
	if(lmk_parser_hasImport(this, name)) {
		return false;
	}

	// This is 
	this->imports.cursor = 0; // Reset the import cursor.
	lmk_vec_push(&this->imports, symbol);
	return true;
}

inline void lmk_parser_joinImports(LmkParser* this, LmkParser* other) {
	int i = 0;
	for(LmkAst* import = lmk_vec_next(&other->imports); is_not_undefined(import); import = lmk_vec_next(&other->imports)) {
		lmk_parser_addImport(this, import->id, import);
		other->imports.raw[i++] = null; // Yeah... we do not want this to deallocate this by accident so undefine this.
	}
	other->imports.cursor = 0;
}

/// @brief Used internally to check if an import job exists so we can prevent cyclic imports.
boolean lmk_parser_hasImportJob(LmkParser* this, char* job) {
	char* path = lmk_vec_next(&this->importJobs);

	// While there are still import jobs to read.
	while(is_not_undefined(path)) {
		if(str_equals(path, job)) {
			// Reset the cursor
			this->importJobs.cursor = 0;
			return true;
		}

		// Move forward with it.
		path = lmk_vec_next(&this->importJobs);
	}

	// Reset the cursor
	this->importJobs.cursor = 0;
	return false; // We failed.
}

int lmk_parser_addImportJob(LmkParser* this, char* path) {
	lmk_vec_push(&this->importJobs, path);
	return this->importJobs.length - 1;
}

void lmk_parser_closeImportJob(LmkParser* this, int id) {
	char* item = lmk_vec_itemAt(&this->importJobs, id);

	if(is_undefined(item)) {
		__lmkPrintError(__FILE__, "Internal error. Attempted to close an import job that did not exist.", __LINE__, 0, true);
	}

	// Deallocate the memory associated with this guy.
	free(item);
	item = undefined;
	this->importJobs.raw[id] = undefined;
}

LmkToken* lmk_parser_eat(LmkParser* this, TokenType expected, const char* errorMessage) {
	LmkToken* token = lmk_vec_next(this->tokens);

	if(is_undefined(token)) {
		LmkToken* last = this->tokens->raw[this->tokens->length - 1];
		terminate_unexpected_end_of_file(this->file, last->line, last->column);
	}

	if(token->type != expected) {
		char buffer[4096];
		sprintf(buffer, "Unexpected token '%s'. Expected %s", token->value, errorMessage);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// You can return the token->
	return token;
}

inline void lmk_parser_parseEndOfStatement(LmkParser* this) {
	lmk_parser_eat(this, TokenSemicolon, "a semicolon ';' that represents the end of this statement");
}

LmkToken* lmk_parser_peek(LmkParser* this, size_t ahead) {
	if((this->tokens->cursor + ahead) > this->tokens->length) {
		LmkToken* last = this->tokens->raw[this->tokens->length - 1];
		terminate_unexpected_end_of_file(this->file, last->line, last->column);
	}

	return this->tokens->raw[this->tokens->cursor + ahead];
}

inline uint32_t get_matching_operator(TokenType token_type) {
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

		case TokenUses: {
			return LmkAstOp_Uses;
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

LmkAst* lmk_parser_includeFromStd(LmkParser* this, LmkString* given) {
	char* std = get_std_path(this);
	LmkString copy;

	// Copy the contents of given into here.
	memcpy(&copy, given, sizeof(copy));
	copy.raw = str_clone(copy.raw); // Shift outside of this

	// Yeah, this is fair enough.
	if(!lmk_dirExists(std)) {
		__lmkPrintError(std, "Could not find the standard library. This is a critical error hence compilation would be aborted.", 0, 0, true);
	}

	LmkString*path = lmk_str_init(std, true); 

	// Since the directory exists...
	lmk_str_replace(given, "std://", "/"); // First take this away to move forward.
	lmk_str_push(given, ".lmk"); // Push the file path suffix to the err... path

	// Join the improved path to the given one.
	lmk_str_push(path, given->raw); // Concatenate this to the path we would be using.

	// If this does not exist...
	if(!lmk_fileExists(path->raw)) {
		LmkToken* token = this->tokens->raw[this->tokens->cursor - 1];
		char buffer[1024];
		sprintf(buffer, "Bad import. The specified import file (which is '%s') does not exist.", path->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Since the file path exists...
	Vec(LmkToken*)* importTokens = lmk_lexer_tokenize(path->raw); // First, tokenize the import stream

	// Next, save the old state of the parser.
	Vec(LmkToken*)* old_tokens = this->tokens;
	char* old_file = this->file;

	// Now, we build the new namespace.
	lmk_str_replace(&copy, "://", "::");
	lmk_str_replace(&copy, "/", "::");

	// Switch to our new stuff..
	this->file = path->raw;
	this->tokens = importTokens;

	// Now, we parse.
	LmkAst* ast = lmk_parser_getImport(this, path->raw);

	if(is_not_undefined(ast)) {
		return ast;
	}

	// If we found nothing here.
	ast = lmk_parser_parse(this, copy.raw);

	// Reset the old stuff.
	this->file = old_file;
	this->tokens = old_tokens;

	// Do cleanup
	lmk_str_dealloc(path);
	free(copy.raw);
	lmk_vec_dealloc(importTokens);

	// Now, you can return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_includeFromSelf(LmkParser* this, LmkString* given) {
	char* root = this->root;
	LmkString copy;

	// Copy the contents of given into here.
	memcpy(&copy, given, sizeof(copy));
	copy.raw = str_clone(copy.raw); // Shift outside of this

	// Yeah, this is fair enough.
	if(!lmk_dirExists(root)) {
		__lmkPrintError(root, "Could not locate project root. This is a critical error hence compilation would be aborted.", 0, 0, true);
	}

	LmkString* path = lmk_str_init(root, true);

	// Since the directory exists...
	lmk_str_replace(given, "self://", "/"); // First take this away to move forward.
	lmk_str_push(given, ".lmk"); // Push the file path suffix to the err... path

	// Join the improved path to the given one.
	lmk_str_push(path, given->raw); // Concatenate this to the path we would be using.

	// If this does not exist...
	if(!lmk_fileExists(path->raw)) {
		LmkToken* token = this->tokens->raw[this->tokens->cursor - 1];
		char buffer[1024];
		sprintf(buffer, "Bad import. The specified import file (which is '%s') does not exist.", path->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Since the file path exists...
	Vec(LmkToken*)* importTokens = lmk_lexer_tokenize(path->raw); // First, tokenize the import stream

	// Next, save the old state of the parser.
	Vec(LmkToken*)* old_tokens = this->tokens;
	char* old_file = this->file;

	// Now, we build the new namespace.
	lmk_str_replace(&copy, "self", this->manifest->name);
	lmk_str_replace(&copy, "://", "::");
	lmk_str_replace(&copy, "/", "::");

	// Switch to our new stuff..
	this->file = path->raw;
	this->tokens = importTokens;

	// Now, we parse.
	LmkAst* ast = lmk_parser_getImport(this, path->raw);

	if(is_not_undefined(ast)) {
		return ast;
	}

	// If we found nothing here.
	ast = lmk_parser_parse(this, copy.raw);

	// Reset the old stuff.
	this->file = old_file;
	this->tokens = old_tokens;

	// Do cleanup
	lmk_str_dealloc(path);
	free(copy.raw);
	lmk_vec_dealloc(importTokens);

	// Now, you can return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_includeFromLibrary(LmkParser* this, LmkString* given) {
	char* root = get_lib_path(this);
	LmkString copy;

	// Copy the contents of given into here.
	memcpy(&copy, given, sizeof(copy));
	copy.raw = str_clone(copy.raw); // Shift outside of this

	// Yeah, this is fair enough.
	if(!lmk_dirExists(root)) {
		__lmkPrintError(root, "Could not find the directory of third party libraries. This is a critical error hence compilation is terminated.", 0, 0, true);
	}

	LmkString*path = lmk_str_init(root, true); 

	// Since the directory exists...
	size_t index = lmk_str_firstIndexOf(given, "://");
	char* substring = lmk_str_substring(given, index + 3, given->length - index - 3); // First take this away to move forward.
	char* dependency = lmk_str_substring(given, 0, index);
	lmk_str_push_char(path, '/');
	lmk_str_push(path, dependency);

	// Look into the dependency in our package and then pull it in.
	LmkPackageDependency* found = lmk_manifest_getDependency(this->manifest, dependency);

	// If this is undefined.
	if(is_undefined(found)) {
		LmkToken* token = this->tokens->raw[this->tokens->cursor - 1];
		char buffer[1024];
		sprintf(buffer, "Cannot find the named dependency '%s' declared inside of the manifest.", dependency);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// This is fine too.
	lmk_str_push_char(path, '/');
	lmk_str_push(path, str_fromInt(found->versionCode, 10));

	// This is the library's root
	LmkString* libraryRoot = lmk_str_init(path->raw, true);
	lmk_str_push(libraryRoot, "/src");

	// This is the dependency manifest.
	LmkPackageManifest* dependencyManifest = lmk_manifest_parse(path->raw);

	// Now append more stuff to the path buffer to, err... find the real file
	lmk_str_push(path, "/src/");
	lmk_str_push(path, substring); // Push the file path suffix to the err... path
	lmk_str_push(path, ".lmk"); // Yeah this should be right

	// If this does not exist...
	if(!lmk_fileExists(path->raw)) {
		LmkToken* token = this->tokens->raw[this->tokens->cursor - 1];
		char buffer[1024];
		sprintf(buffer, "Bad import. The specified import file (which is '%s') does not exist.", path->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Since the file path exists...
	Vec(LmkToken*)* importTokens = lmk_lexer_tokenize(path->raw); // First, tokenize the import stream

	// Now, we build the new namespace.
	lmk_str_replace(&copy, "://", "::");
	lmk_str_replace(&copy, "/", "::");

	// Now, we parse
	LmkAst* ast = lmk_parser_getImport(this, path->raw);

	if(is_not_undefined(ast)) {
		return ast;
	}

	LmkParser* parser = lmk_parser_init(importTokens, path->raw, libraryRoot->raw, dependencyManifest);
	ast = lmk_parser_parse(parser, copy.raw);

	// Join the imports in both namespaces
	lmk_parser_joinImports(this, parser);

	// Do cleanup
	lmk_str_dealloc(path);
	lmk_str_dealloc(libraryRoot);
	free(copy.raw);
	lmk_parser_dealloc(parser);
	free(dependency);
	free(substring);

	// Now, you can return this abstract syntax tree.
	return ast;
}

void lmk_parser_parseIncludeStatement(LmkParser* this) {
	// First, eat the include token->
	lmk_parser_eat(this, TokenInclude, "??");

	// Next, we fetch the URI of the namespace to import.
	LmkToken* uri = lmk_parser_eat(this, TokenLiteralString, "a valid string that denotes a namespace URI");

	// After that, we create the path
	LmkString* path = lmk_str_init(uri->value, true);

	// This is the abstract syntax tree that represents the namespace we are importing.
	LmkAst* ast = null;

	// The identifier of the import job we are running
	int jobId = 0;

	if(str_equals(path->raw, "self://main")) {
		__lmkPrintError(this->file, "Illegal import instruction. No namespace is authorized to import the main namespace.", uri->line, uri->column, true);
	}

	//? If there is an import job running for this particular dude
	if(lmk_parser_hasImportJob(this, path->raw)) {
		__lmkPrintInternalWarning(path->raw, "Found an infinitely recursive dependency. This means that this was imported while an import job was already runnning for it.");
	}

	else {
		jobId = lmk_parser_addImportJob(this, str_clone(path->raw));
	}

	// Okay, to move forward.
	if(lmk_str_startsWith(path, "std://")) {
		ast = lmk_parser_includeFromStd(this, path);
	}

	else if(lmk_str_startsWith(path, "self://")) {
		ast = lmk_parser_includeFromSelf(this, path);
	}

	else {
		ast = lmk_parser_includeFromLibrary(this, path);
	}

	// Let's check if the next token is an as
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this is a token as expression...
	if(token->type == TokenAs) {
		// Eat the as token->
		lmk_parser_eat(this, TokenAs, "??");

		// Fair enough, now eat the identifier.
		LmkToken* identifier = lmk_parser_eat(this, TokenIdentifier, "an identifier that would denote the alias for this namespace");

		if(lmk_parser_hasImport(this, ast->id)) {
			__lmkPrintInternalWarning(ast->id, "Skipping alias import because its parent namespace has already been fully imported in this context.");
			goto cleanup;
		}

		// If this was not added.
		if(!lmk_parser_addImport(this, identifier->value, ast)) {
			__lmkPrintInternalWarning(identifier->value, "Skipping alias import because the requested alias has already been used in this scope.");
			goto cleanup;
		}
	}

	else {
		// Add this import to the 
		if(!lmk_parser_addImport(this, ast->id, ast)) {
			__lmkPrintInternalWarning(ast->id, "Skipping an import because the parent has already been imported in this context.");
		}
	}

	// As part of clean up...
	cleanup:
	lmk_parser_closeImportJob(this, jobId);
	lmk_str_dealloc(path);
	lmk_parser_parseEndOfStatement(this); // Throw away the semicolon as well.
}

void lmk_parser_parseSpecificIncludeStatement(LmkParser* this) {
	lmk_parser_eat(this, TokenFrom, "??");

	// Next, we fetch the URI of the namespace to import.
	LmkToken* uri = lmk_parser_eat(this, TokenLiteralString, "a valid string that denotes a namespace URI");

	// After that, we create the path
	LmkString* path = lmk_str_init(uri->value, true);

	// The identifier of the import job we are running
	int jobId = 0;

	// This is fair enough
	LmkAst* ast = null;

	//! If this is the main namespace...
	if(str_equals(path->raw, "self://main")) {
		__lmkPrintError(this->file, "Illegal import instruction. No namespace is authorized to import the main namespace.", uri->line, uri->column, true);
	}

	//? If there is an import job running for this particular dude
	if(lmk_parser_hasImportJob(this, path->raw)) {
		__lmkPrintInternalWarning(path->raw, "Found an infinitely recursive dependency. This means that this was imported while an import job was already runnning for it.");
	}

	else {
		jobId = lmk_parser_addImportJob(this, str_clone(path->raw));
	}

	// Okay, to move forward.
	if(lmk_str_startsWith(path, "std://")) {
		ast = lmk_parser_includeFromStd(this, path);
	}

	else if(lmk_str_startsWith(path, "self://")) {
		ast = lmk_parser_includeFromSelf(this, path);
	}

	else {
		ast = lmk_parser_includeFromLibrary(this, path);
	}

	// Next, eat the include keyword.
	lmk_parser_eat(this, TokenInclude, "the 'include' keyword");

	// This is fair enough...
	LmkToken* token = lmk_parser_eat(this, TokenLParen, "an opening parenthesis '(' to start the list of the symbols to import from the namespace");

	// While this is not a closing parenthesis
	while(token->type != TokenRParen) {
		// The symbol token precisely.
		LmkToken* symbolToken = lmk_parser_eat(this, TokenIdentifier, "an identifier denoting the name of a Symbol (a function, runnable, class, base, attribute, etc)");

		// The identifier of the symbol token
		LmkString* symbolIdentifier = lmk_str_init(symbolToken->value, true);

		// Look ahead by 1 to find what is next.
		token = lmk_parser_peek(this,  0);

		// If token is a left parenthesis... if this lad wants a function or something...
		if(token->type == TokenLParen) {
			// Push the opening parenthesis...
			lmk_str_push_char(symbolIdentifier, '(');

			// Eat the left parenthesis.
			lmk_parser_eat(this, TokenLParen, "???");

			// This should then look forward.
			token = lmk_parser_peek(this, 0);

			// While this is not the end of the argument list.
			while(token->type != TokenRParen) {
				char* dataType = null;

				// If the next token is a primitive type.
				if(token->type == TokenPrimitiveType) { // If this is a primitive type.
					token = lmk_parser_eat(this, TokenPrimitiveType, "ERROR in lmk_parseFunctionDeclaration(LmkParser *, LmkAst *). Failed to eat a token that denotes a primitive type.");
					dataType = str_clone(lmk_getTypenameFromToken(this, token));
				}

				// TODO: Parse for method as a type.
				else if(token->type == TokenFunction || token->type == TokenRunnable) {
				
				}

				else {
					token = lmk_parser_eat(this, TokenIdentifier, "an identifier of a class that denotes a type");
					dataType = str_clone(token->value); // We do not do any lookups yet.
				}

				// Push this to the identifier.
				lmk_str_push(symbolIdentifier, dataType);
				free(dataType); // Deallocate this.

				// Move forward
				token = lmk_parser_peek(this, 0);

				// If this is a semicolon
				if(token->type == TokenSemicolon) {
					lmk_parser_eat(this, TokenSemicolon, "???????????");
					token = lmk_parser_peek(this, 0);
					lmk_str_push_char(symbolIdentifier, ',');
				}
			}

			lmk_parser_eat(this, TokenRParen, "a closing parenthesis ')' for the argument type list");
			lmk_str_push_char(symbolIdentifier, ')');

			// Look after that.
			token = lmk_parser_peek(this, 0);
		}

		// Locate the symbol inside the namespace that blows by ye name specified.
		LmkAst* symbol = lmk_ast_getSymbolById(ast, symbolIdentifier->raw);

		// If there is no such symbol in the namespace...
		if(is_undefined(symbol)) {
			char buffer[1024];
			sprintf(buffer, "No such symbol in the namespace with the unique identifier '%s'\n", symbolIdentifier->raw);
			__lmkPrintError(this->file, buffer, symbolToken->line, symbolToken->column, true);
		}

		// Since the symbol exists...
		if(!lmk_parser_addImport(this, symbol->id, symbol)) {
			__lmkPrintInternalWarning(symbol->id, "Skipping an import because the parent has already been imported in this context.");
		}

		// Move to the next token
		token = lmk_parser_peek(this, 0);

		// If the next token is not a closing parenthesis... it can only be a comma.
		if(token->type != TokenRParen) {
			lmk_parser_eat(this, TokenComma, "a comma to separate the symbols you are importing from the namespace");
			token = lmk_parser_peek(this, 0); // Yeah, now we look ahead.
		}
	}

	// As part of clean up...
	lmk_parser_eat(this, TokenRParen, "a closing parenthesis ')' to terminate the list of the symbols to import from the namespace");
	lmk_parser_closeImportJob(this, jobId);
	lmk_str_dealloc(path);
	lmk_parser_parseEndOfStatement(this); // Throw away the semicolon as well.
}

void lmk_parser_adjustExpressionType(LmkParser* this, LmkAst* context, LmkAst* ast) {
	// Adjust the type information for the LHS
	if(lmk_ast_isLogicalOperation(ast)) {
		ast->dataType = lmk_getTypeName(this, "boolean");
		ast->typeName = str_clone(ast->dataType);
		ast->typeClass = lmk_getClassDeclaration(this, "boolean");
	}

	// if this is a typecast...
	else if(ast->op == LmkAstOp_Typecast) {
		if(ast->rhs->type != LmkAstType_TypeIdentifier) {
			__lmkPrintError(this->file, "Found a typecast expression but the right hand side was not a typename.", ast->rhs->line, ast->rhs->column, true);
		}
		ast->typeName = str_clone(ast->rhs->typeName);
		ast->typeClass = ast->rhs->typeClass;
		ast->dataType = str_clone(ast->rhs->dataType);
	}

	// If there is no op
	else if(ast->op == LmkAstOp_None) {
		// We do nothing.
	}

	else {
		ast->dataType = lmk_getTypeName(this, "int");
		ast->typeName = str_clone(ast->dataType);
		ast->typeClass = lmk_getClassDeclaration(this, "int");
	}
}

LmkAst* lmk_parser_parseExpressionWithLHS(LmkParser* this, LmkAst* context, LmkToken* token, LmkAst* lhs) {
	if(lhs->op != LmkAstOp_Typecast) {
		if(lmk_ast_isLogicalOperation(lhs) && !lmk_is_logical_operator(token)) {
			__lmkPrintError(this->file, "The left hand side of an expression was evaluated to be a logical operation. Therefore, the operation and the right hand side must be logical.", token->line, token->column, true);
		}

		if((lmk_ast_isBitwiseOperation(lhs) || lmk_ast_isArithmeticOperation(lhs)) && lmk_is_logical_operator(token)) {
			__lmkPrintError(this->file, "The left hand side of an expression was evaluated to be a mathematical operation. Therefore, the operation and the right hand side must be mathematical.", token->line, token->column, true);
		}
	}

	// This is what we are returning.
	LmkAst* ast = lmk_ast_init(LmkAstType_Expression);
	ast->line = token->line;
	ast->column = token->column;
	ast->lhs = lhs;
	ast->id = str_clone("$expression");
	ast->op = get_matching_operator(token->type);
	ast->rhs = lmk_parser_parseExpression(this, context); // Parse the expression from this context.
	ast->symbolType = LmkSymbolType_Expression;

	// Something like this.
	if(ast->op == LmkAstOp_Typecast) {
		if(ast->rhs->type != LmkAstType_TypeIdentifier) {
			__lmkPrintError(this->file, "Found a typecast expression but the right hand side was not a typename.", ast->rhs->line, ast->rhs->column, true);
		}
	}

	// Adjust the type information of the expression
	lmk_parser_adjustExpressionType(this, context, ast);

	// Return this abstract syntax tree.
	return ast;
}

LmkAst* lmk_parser_parseExpression_0(LmkParser* this, LmkAst* context) {
	// Start by parsing any expressions in range of a higher order of precedence. For the highest precedence
	// 0, the only possible symbol that can have a higher order of precedence is a statement.
	LmkAst* lhs = lmk_parser_parseStatement(this, context, true);

	// Peek to see the token at the very top of this.
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this operator has a precedence of 3.
	if(lmk_getOperatorPrecedence(token) == 0) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "???");

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	// Just return the left hand side.
	return lhs;
}

LmkAst* lmk_parser_parseExpression_1(LmkParser* this, LmkAst* context) {
	// Start by parsing any expressions in range of a higher order of precedence.
	LmkAst* lhs = lmk_parser_parseExpression_0(this, context);

	// Peek to see the token at the very top of this.
	LmkToken* token = lmk_parser_peek(this, 0);

	// Set the type up for this.
	lmk_parser_adjustExpressionType(this, context, lhs);

	// If this operator has a precedence of 1.
	if(lmk_getOperatorPrecedence(token) == 1) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "???");

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	// Just return the left hand side.
	return lhs;	
}

LmkAst* lmk_parser_parseExpression_2(LmkParser* this, LmkAst* context) {
	// Start by parsing any expressions in range of a higher order of precedence.
	LmkAst* lhs = lmk_parser_parseExpression_1(this, context);

	// Peek to see the token at the very top of this.
	LmkToken* token = lmk_parser_peek(this, 0);

	// Set the type up for this.
	lmk_parser_adjustExpressionType(this, context, lhs);

	// If this operator has a precedence of 2.
	if(lmk_getOperatorPrecedence(token) == 2) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "???");

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	// Just return the left hand side.
	return lhs;
}

LmkAst* lmk_parser_parseExpression_3(LmkParser* this, LmkAst* context) {
	// Start by parsing any expressions in range of a higher order of precedence.
	LmkAst* lhs = lmk_parser_parseExpression_2(this, context);

	// Peek to see the token at the very top of this.
	LmkToken* token = lmk_parser_peek(this, 0);

	// Set the type up for this.
	lmk_parser_adjustExpressionType(this, context, lhs);

	// If this operator has a precedence of 3.
	if(lmk_getOperatorPrecedence(token) == 3) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "???");

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	// Just return the left hand side.
	return lhs;
}

LmkAst* lmk_parser_parseExpression_4(LmkParser* this, LmkAst* context) {
	// Start by parsing any expressions in range of a higher order of precedence.
	LmkAst* lhs = lmk_parser_parseExpression_3(this, context);

	// Peek to see the token at the very top of this.
	LmkToken* token = lmk_parser_peek(this, 0);

	// Set the type up for this.
	lmk_parser_adjustExpressionType(this, context, lhs);

	// If this operator has a precedence of 4.
	if(lmk_getOperatorPrecedence(token) == 4) {
		// This is fair enough.
		token = lmk_parser_eat(this, token->type, "???");

		// Return this instead.
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	// Just return the left hand side.
	return lhs;
}

LmkAst* lmk_parser_parseExpression(LmkParser* this, LmkAst* context) {
	LmkToken* token = lmk_parser_peek(this, 0);
	LmkAst* lhs = null;
	boolean alreadyGrouped = token->type == TokenLParen;

	// If this is already grouped
	if(alreadyGrouped) {
		// Eat the left parenthesis.
		lmk_parser_eat(this, TokenLParen, "??????????");
		lhs = lmk_parser_parseExpression(this, context); // The left hand side should typically be an expression parse away.
		lmk_parser_eat(this, TokenRParen, "a closing parenthesis ')' to mark the end of this grouped expression.");
	}

	else {
		// The left hand side here would be some expression that might be at the lowest level of precedence.
		lhs = lmk_parser_parseExpression_4(this, context);
	}

	// Adjust the type of this one now
	lmk_parser_adjustExpressionType(this, context, lhs);

	// Now we look at what comes next after the LHS.
	token = lmk_parser_peek(this, 0);

	// If the next token is still an operator
	if(lmk_is_operator(token)) {
		token = lmk_parser_eat(this, token->type, "??????");

		// If the left hand side was a logical operation and this is not a logical operator....
		return lmk_parser_parseExpressionWithLHS(this, context, token, lhs);
	}

	return lhs;
}

LmkAst* lmk_parser_parseStatement(LmkParser* this, LmkAst* context, boolean standalone) {
	// First, we look at the token on top.
	LmkToken* token = lmk_parser_peek(this, 0);

	// If this is an empty statement
	if(token->type == TokenSemicolon) {
		if(__compiler->warningLevel > LMK_LEVEL_WARNING_NONE) {
			__lmkPrintWarning(this->file, "Found an empty statement (which is basically a stray semicolon)", token->line, token->column);
		}

		// Eat the semicolon
		lmk_parser_eat(this, TokenSemicolon, "????????????");
	}

	else if(token->type == TokenLParen) {
		// At this level, this is all that can happen in a parenthesis.
		return lmk_parser_parseExpression(this, context);
	}

	// If this is a unary negation...
	else if(token->type == TokenMinus) {
		// Eat the token first.
		lmk_parser_eat(this, token->type, "????????????");

		// Now...
		LmkAst* unaryNegation = lmk_ast_init(LmkAstType_Expression);
		unaryNegation->line = token->line;
		unaryNegation->column = token->column;
		unaryNegation->op = LmkAstOp_UnaryNegate;
		unaryNegation->symbolType = LmkSymbolType_Expression;
		unaryNegation->id = "$std::internal::ops";
		unaryNegation->rhs = lmk_parser_parseStatement(this, context, standalone);
		unaryNegation->dataType = str_clone(unaryNegation->rhs->dataType);
		unaryNegation->typeName = str_clone(unaryNegation->rhs->typeName);
		unaryNegation->typeClass = unaryNegation->rhs->typeClass;
		return unaryNegation;
	}

	// If this is a unary not operation
	else if(token->type == TokenNot) {
		// Eat the token first.
		lmk_parser_eat(this, token->type, "????????????");

		// Now...
		LmkAst* ast = lmk_ast_init(LmkAstType_Expression);
		ast->line = token->line;
		ast->column = token->column;
		ast->op = LmkAstOp_Not;
		ast->symbolType = LmkSymbolType_Expression;
		ast->id = "$std::internal::ops";
		ast->rhs = lmk_parser_parseStatement(this, context, standalone);
		return ast;
	}

	// If this is a unary not null operation
	else if(token->type == TokenQuestionMark) {
		// Eat the token first.
		lmk_parser_eat(this, token->type, "????????????");

		// Now...
		LmkAst* ast = lmk_ast_init(LmkAstType_Expression);
		ast->line = token->line;
		ast->column = token->column;
		ast->op = LmkAstOp_UnaryNotNull;
		ast->symbolType = LmkSymbolType_Expression;
		ast->id = "$std::internal::ops";
		ast->typeClass = lmk_getClassDeclaration(this, "boolean");
		ast->rhs = lmk_parser_parseStatement(this, context, standalone);
		return ast;
	}

	// If this is a unary is null operator
	else if(token->type == TokenWhenNull) {
		// Eat the token first.
		lmk_parser_eat(this, token->type, "????????????");

		// Now...
		LmkAst* ast = lmk_ast_init(LmkAstType_Expression);
		ast->line = token->line;
		ast->column = token->column;
		ast->op = LmkAstOp_UnaryIsNull;
		ast->symbolType = LmkSymbolType_Expression;
		ast->id = "$std::internal::ops";
		ast->typeClass = lmk_getClassDeclaration(this, "boolean");
		ast->rhs = lmk_parser_parseStatement(this, context, standalone);
		return ast;
	}

	// If this is an integer literal...
	else if(token->type == TokenLiteralInt) {	// Now...
		LmkAst* ast = lmk_ast_init(LmkAstType_Integer);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw");
		ast->alias = str_clone(ast->id);
		ast->typeName = str_clone("std::types::integer::int<64>");
		ast->dataType = str_clone(ast->typeName);
		ast->typeClass = lmk_getClassDeclaration(this, "int");
		ast->raw = str_clone(token->value); // The raw value of this AST.
		
		if(standalone) {
			// Eat the token then.
			lmk_parser_eat(this, token->type, "????????????");
			return ast;
		}

		// If this is not standalone
		lmk_ast_dealloc(ast); // Deallocate this AST because we do not need it.

		// Now, attempt to parse a mathematical expression in this context.		
		return lmk_parser_parseExpression(this, context);
	}

	// If this is a floating point literal...
	else if(token->type == TokenLiteralFloat) {	// Now...
		LmkAst* ast = lmk_ast_init(LmkAstType_Float);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw");
		ast->alias = str_clone(ast->id);
		ast->typeName = str_clone("std::types::decimal::float<64>");
		ast->dataType = str_clone(ast->typeName);
		ast->typeClass = lmk_getClassDeclaration(this, "float");
		ast->raw = str_clone(token->value); // The raw value of this AST.

		if(standalone) {
			// Eat the token then.
			lmk_parser_eat(this, token->type, "????????????");
			return ast;
		}

		// If this is not standalone
		lmk_ast_dealloc(ast); // Deallocate this AST because we do not need it.

		// Now, attempt to parse a mathematical expression in this context.		
		return lmk_parser_parseExpression(this, context);
	}

	// If this is a String literal...
	else if(token->type == TokenLiteralString) {	// Now...
		LmkAst* ast = lmk_ast_init(LmkAstType_String);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw");
		ast->alias = str_clone(ast->id);
		ast->typeName = str_clone("std::types::strings::string");
		ast->dataType = str_clone(ast->typeName);
		ast->typeClass = lmk_getClassDeclaration(this, "string");
		ast->raw = str_clone(token->value); // The raw value of this AST.

		if(standalone) {
			// Eat the token then.
			lmk_parser_eat(this, token->type, "????????????");
			return ast;
		}

		// If this is not standalone
		lmk_ast_dealloc(ast); // Deallocate this AST because we do not need it.

		// Now, attempt to parse a mathematical expression in this context.		
		return lmk_parser_parseExpression(this, context);
	}

	// Now for null literals...
	else if(token->type == TokenLiteralNull) {
		LmkAst* ast = lmk_ast_init(LmkAstType_Null);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw");
		ast->alias = str_clone(ast->id);
		ast->typeName = str_clone("std::types::base::nullable_i");
		ast->dataType = str_clone(ast->typeName);
		ast->typeClass = lmk_getClassDeclaration(this, "nullable_i");
		ast->raw = str_clone(token->value); // The raw value of this AST.

		if(standalone) {
			// Eat the token then.
			lmk_parser_eat(this, token->type, "????????????");
			return ast;
		}

		// If this is not standalone
		lmk_ast_dealloc(ast); // Deallocate this AST because we do not need it.

		// Now, attempt to parse a mathematical expression in this context.		
		return lmk_parser_parseExpression(this, context);
	}

	// Now for boolean literals...
	else if(token->type == TokenLiteralBoolean) {
		LmkAst* ast = lmk_ast_init(LmkAstType_Boolean);
		ast->line = token->line;
		ast->column = token->column;
		ast->symbolType = LmkSymbolType_Literal;
		ast->id = str_clone("$raw");
		ast->alias = str_clone(ast->id);
		ast->typeName = str_clone("std::types::base::boolean");
		ast->dataType = str_clone(ast->typeName);
		ast->typeClass = lmk_getClassDeclaration(this, "boolean");
		ast->raw = str_clone(token->value); // The raw value of this AST.

		if(standalone) {
			// Eat the token then.
			lmk_parser_eat(this, token->type, "????????????");
			return ast;
		}

		// If this is not standalone
		lmk_ast_dealloc(ast); // Deallocate this AST because we do not need it.

		// Now, attempt to parse a mathematical expression in this context.		
		return lmk_parser_parseExpression(this, context);
	}

	else if(token->type == TokenIdentifier) {
		// Look ahead for what may come next. It is usually probably an opening parenthesis which would make it
		// a function call, or a '::' which would make it a static object reference or a '.' which would make it a
		// field object reference.
		LmkToken* lookAhead = lmk_parser_peek(this, 1);

		// if this is a function call
		if(lookAhead->type == TokenLParen) {
			if(standalone) { // We only parse function calls as standalone values.
				// The string where we keep the identifier of the 
				LmkString* uniqueID = lmk_str_init(token->value, true);

				// For now we do not care if it is null or not. We just do it.
				LmkAst* ast = lmk_ast_init(LmkAstType_FunctionCall);
				ast->line = token->line;
				ast->column = token->column;
				ast->mutable = false;
				ast->id = str_clone("$functionCall");
				ast->lhs = lmk_ast_init(LmkAstType_Parametric);
				ast->lhs->line = token->line;
				ast->lhs->column = token->column;
				ast->lhs->mutable = false;
				ast->lhs->id = "$functionArgs";
				ast->lhs->context = ast;
				ast->lhs->children = lmk_vec_init(Pointer);
				ast->lhs->children->mutable = true;

				// Add a dependency to the context of this one.
				lmk_ast_addDependency(context, ast);

				// Now... we eat the identifier.
				lmk_parser_eat(this, TokenIdentifier, "???");
				lmk_parser_eat(this, TokenLParen, "???");

				// Push the opening parenthesis to the... string.
				lmk_str_push_char(uniqueID, '(');

				// Move forward a little bit.
				token = lmk_parser_peek(this, 0);

				// While this is not the end of the road
				while(token->type != TokenRParen) {
					uint32_t flags = 0;

					// if this token is the mut keyword.
					if(token->type == TokenMutable) {
						// Push the mutable keyword and one space to the identifier.
						lmk_str_push(uniqueID, "mut ");

						// Eat the mutable token
						lmk_parser_eat(this, TokenMutable, "???");

						// Make the parameter mutable.
						flags |= LmkAstFlag_Mutable;

						// Advance token to the next string.
						token = lmk_parser_peek(this, 0);
					}

					// If this even happens...
					LmkAst* param = lmk_parser_parseStatement(this, context, false);
					param->flags = flags;

					if(is_undefined(param->id)) {
						param->id = str_clone("$functionParam");
					}

					// Now, we get the data type of this lad and push it to the uniqueID
					lmk_str_push(uniqueID, param->dataType);

					// Move the token forward once more.
					token = lmk_parser_peek(this, 0);

					// If we find a comma...
					if(token->type == TokenComma) {
						// Push the comma too.
						lmk_str_push(uniqueID, ",");

						// Eat the comma
						lmk_parser_eat(this, TokenComma, "failed to eat the comma while parsing the arguments list of a function declaration.\n");

						// Move forward and push this to the list of parameters.
						token = lmk_parser_peek(this, 0);
					}

					// This is what we to the top.
					lmk_vec_push(ast->lhs->children, param);
				}

				// This is fine.
				lmk_parser_eat(this, TokenRParen, "a right parenthesis to close the list of arguments");
				lmk_str_push_char(uniqueID, ')');

				// This is moving forward from this
				token = lmk_parser_peek(this,  0);

				// If we find this as a constructor...
				LmkAst* function = lmk_getClassDeclaration(this, uniqueID->raw);

				// If this is in fact a constructor...
				if(is_not_undefined(function)) {
					// TODO: Parse this constructor reference....
				}

				else {
					// Else, we can parse this as a 
					function = lmk_parser_getSymbolById(this, context, uniqueID->raw);	
				}

				/* 
				 * TODO: Check if this is undefined and report an error. If it is not an undefined pointer however,
				 * remember to set the typename, alias, id, typeClass, dataType, and everything else of the function
				 * call to that of the parent declaration. 
				 */

				// Return this abstract syntax tree.
				return ast;
			}

			else {
				return lmk_parser_parseExpression(this, context);
			}
		}

		// If this is a static object reference....
		else if(lookAhead->type == TokenStaticReference) {

		}

		// If this is a class level field reference.
		else if(lookAhead->type == TokenDotClass) {

		}

		// This is just a NORMAL identifier.
		else {
			// First, we get the variable this identifier represents at this context.
			LmkAst* var = lmk_parser_getSymbolById(this, context, token->value);

			// If there is no such variable at this scope..
			if(is_undefined(var)) {
				char buffer[512];
				sprintf(buffer, "Use of an undeclared variable with the name '%s'. All variables must be declared at a given scope before their first use.\n", token->value);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			// If we did find the identifier...
			LmkAst* ast = lmk_ast_init(LmkAstType_Identifier);
			ast->column = token->column;
			ast->line = token->line;
			ast->context = context;
			ast->alias = str_clone(var->alias);
			ast->dataType = str_clone(var->dataType);
			ast->dependencies = var->dependencies;
			ast->directive = var->directive;
			ast->flags = var->flags;
			ast->id = str_clone(token->value);
			ast->mutable = var->mutable;
			ast->op = var->op;
			ast->scope = var->scope;
			ast->symbolType = var->symbolType;
			ast->typeClass = var->typeClass;
			ast->typeName = str_clone(var->typeName);
			ast->value = var->value;

			if(standalone) {
				// First, eat the identifier.
				token = lmk_parser_eat(this, TokenIdentifier, "???");
				return ast;
			}

			// First, deallocate the AST.
			lmk_ast_dealloc(ast);

			// Then return an expression.
			return lmk_parser_parseExpression(this, context);
		}
	}

	else {
		printf("Unknown token type '%d' with value '%s' on line #%ld\n", token->type, token->value, token->line);
	}

	return null;	
}

LmkAst* lmk_parser_parseStatementInNamespace(LmkParser* this, LmkAst* namespace) {
	LmkToken* token = lmk_parser_peek(this, 0);

	if(token->type == TokenFunction) {
		return lmk_parseFunctionDeclaration(this, namespace);
	}

	else if(token->type == TokenLet) {
		return lmk_parseVariableDeclaration(this, namespace);
	}

	else if(lmk_is_modifier_for_symbol(token)) {
		// First, get the modifiers.
		__LmkModifiers mods = lmk_getModifiersInNamespace(this, true);

		// Now...
		LmkAst* ast = lmk_parser_parseStatementInNamespace(this, namespace);

		if(is_undefined(ast)) {
			__lmkPrintError(this->file, "ERROR in lmk_parser_parseStatementInNamespace(LmkParser *, LmkAst *). Failed to apply modifiers to a symbol because the symbol returned was undefined.", token->line, token->column, true);
		}

		// Now... add the modifiers for this.
		ast->flags = mods.flags;
		ast->scope = mods.scope;

		// Return this AST.
		return ast;
	}

	else {
		lmk_parser_terminateUnexpectedTokenInNamespace(this->file, token);
		return null;
	}
}

LmkAst* lmk_parser_parse(LmkParser* this, char* id) {
	LmkAst* ast = lmk_ast_init(LmkAstType_Namespace);
	ast->id = str_clone(id);
	ast->alias = str_clone(id);
	ast->dataType = str_clone("$std::internal::__namespace_i");

	// Set up the children vector.
	ast->children = lmk_vec_init(Pointer);
	ast->children->mutable = true; // This needs to be mutable.

	// For the next token.
	LmkToken* token = lmk_parser_peek(this, 0);

	// While this is not the end of the file...
	while(token->type != TokenEof) {
		if(token->type == TokenInclude) {
			lmk_parser_parseIncludeStatement(this);
		}

		else if(token->type == TokenFrom) {
			lmk_parser_parseSpecificIncludeStatement(this);
		}

		else {
			LmkAst* result = lmk_parser_parseStatementInNamespace(this, ast);

			if(is_undefined(result)) {
				__lmkPrintError(__FILE__, "Internal error. A parse result for the lmk_parser_parseStatementInNamespace(LmkParser*) function returned an undefined pointer.", token->line, token->column, true);
			}

			// Append this to the namespace as a child
			lmk_ast_addChild(ast, result);
		}

		// Advance.
		token = lmk_parser_peek(this, 0);
	}

	// Eat the trailing EOF token->
	lmk_parser_eat(this, TokenEof, "end of the file");
	ast->children->mutable = false; // This is no longer mutable.
	ast->children->cursor = 0;

	printf("%s\n", lmk_ast_toString(ast));

	// Return the abstract syntax tree.
	return ast;	
}
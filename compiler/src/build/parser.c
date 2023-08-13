#include <lmc/lexer.h>
#include <lmc/parser.h>
#include <lmk/console.h>
#include <lmk/fs.h>
#include <lmc/build.h>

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
	parser->file = entry;
	parser->manifest = manifest;
	parser->root = root;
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

	free(this->imports.raw);

	// Deallocate the list of tokens associated with this parser.
	lmk_vec_dealloc(this->tokens);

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
		|| token->type == TokenNative || token->type == TokenDynamic;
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
	return TokenBitwiseAnd || TokenBitwiseLShift || TokenBitwiseXor || TokenBitwiseRShift || TokenBitwiseOr;
}

/**
 This is used to check if a given operator denotes a logical operator.
*/
boolean lmk_is_logical_operator(LmkToken* token)  {
	return 	TokenLogicalAnd || TokenGreater ||  TokenGreaterOrEqual ||
		TokenLesser || TokenLesserOrEqual || TokenLogicalNot ||
		TokenLogicalEquals || TokenLogicalOr || TokenInstanceOf ||
		TokenUses;
}

/**
 This is used to check if a given operator denotes a binary or unary operator.
*/
boolean lmk_is_operator(LmkToken* token) {
	return token->type == TokenAs ||  lmk_is_arithmetic_operator(token) || lmk_is_logical_operator(token) || lmk_is_bitwise_operator(token);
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

char* lmk_getTypeName(LmkParser* this, LmkToken* token) {
	// If this is a function type...
	if(str_equals_any(token->value, (char*[]){ "runnable", "function"}, 2)) {
		return "std::types::method::method_i";
	}

	else if(str_equals(token->value, "boolean")) {
		return "std::types::base::boolean";
	}

	else if(str_equals(token->value, "int")) {
		return "std::types::integer::int<64>";
	}

	else if(str_equals(token->value, "long")) {
		return "std::types::integer::int<128>";
	}

	/*else if(str_equals(token->value, "very_long")) {
		return "std::types::integer::int<256>";
	}*/

	else if(str_equals(token->value, "float")) {
		return "std::types::decimal::float<64>";
	}

	/*else if(str_equals(token->value, "very_precise")) {
		return "std::types::decimal::float<256>";
	}*/

	else if(str_equals(token->value, "string")) {
		return "std::types::strings::string";
	}

	else if(str_equals(token->value, "any")) {
		return "std::types::any::any";
	}

	else if(str_equals(token->value, "arena_i")) {
		
	}

	else if(token->type != TokenPrimitiveType) {
		__lmkPrintError(this->file, "Found use of a reserved keyword. This is a keyword that is not yet implemented by the Landmark development team. You would know in the future when it is however implemented.", token->line, token->column, true);
		return "$reserved";
	}
}

boolean lmk_parser_addImport(LmkParser* this, char* name, LmkAst* symbol) {
	LmkAst* current = lmk_vec_next(&this->imports);

	// This is 
	if(is_not_undefined(current)) {
		// Loop this up
		if(str_equals_any(name, (char*[]){ current->id, current->alias }, 2)) {
			this->imports.cursor = 0; // This is the cursor
			return false;
		}

		// Move forward
		current = lmk_vec_next(&this->imports);
	}

	// This is 
	this->imports.cursor = 0; // Reset the import cursor.
	lmk_vec_push(&this->imports, symbol);
	return true;
}

boolean lmk_parser_hasImport(LmkParser* this, char* name) {
	for(LmkAst* current = lmk_vec_next(&this->imports); is_not_undefined(current); current = lmk_vec_next(&this->imports)) {
		if(str_equals_any(name, (char*[]){ current->id, current->alias }, 2)) {
			this->imports.cursor = 0; // This is the cursor
			return true;
		}
	}

	this->imports.cursor = 0; // Reset the cursor.
	return false;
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
		return null;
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
	LmkAst* ast = lmk_parser_parse(this, copy.raw);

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
	LmkAst* ast = lmk_parser_parse(this, copy.raw);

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

	// Spawn a new parser for this guy
	LmkParser* parser = lmk_parser_init(importTokens, path->raw, libraryRoot->raw, dependencyManifest);
	LmkAst* ast = lmk_parser_parse(parser, copy.raw);

	// Join the imports in both namespaces
	lmk_parser_joinImports(this, parser);

	// Do cleanup
	lmk_str_dealloc(path);
	lmk_str_dealloc(libraryRoot);
	free(copy.raw);
	lmk_vec_dealloc(importTokens);
	lmk_parser_dealloc(parser);
	free(dependency);
	free(substring);
	lmk_manifest_dealloc(dependencyManifest);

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

	// For debugging purposes now, print the AST for now.
	printf("%s\n", lmk_ast_toString(ast));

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
		if(lmk_parser_addImport(this, ast->id, ast)) {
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

	// For debugging purposes now, print the AST for now.
	printf("%s\n", lmk_ast_toString(ast));

	// This is fair enough...
	LmkToken* token = lmk_parser_eat(this, TokenLParen, "an opening parenthesis '(' to start the list of the symbols to import from the namespace");

	// While this is not a closing parenthesis
	while(token->type != TokenRParen) {
		// The symbol token precisely.
		LmkToken* symbolToken = lmk_parser_eat(this, TokenIdentifier, "an identifier denoting the name of a Symbol (a function, runnable, class, base, attribute, etc)");

		// The identifier of the symbol token
		char* symbolIdentifier = symbolToken->value;

		// Locate the symbol inside the namespace that blows by ye name specified.
		LmkAst* symbol = lmk_ast_getSymbolById(ast, symbolIdentifier);

		// If there is no such symbol in the namespace...
		if(is_undefined(symbol)) {
			__lmkPrintError(this->file, "No such symbol in the namespace with this name", symbolToken->line, symbolToken->column, true);
		}

		// Since the symbol exists...
		if(lmk_parser_addImport(this, symbol->id, symbol)) {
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

LmkAst* lmk_parser_parseStatementInNamespace(LmkParser* this, LmkAst* namespace) {
	LmkToken* token = lmk_parser_peek(this, 0);

	if(token->type == TokenFunction) {

	}

	else if(token->type == TokenLet) {

	}

	else if(lmk_is_modifier_for_symbol(token)) {
		printf("Found a modifier for a symbol!\n");
	}

	else {
		lmk_parser_terminateUnexpectedTokenInNamespace(this->file, token);
	}

	return null;
}

LmkAst* lmk_parser_parse(LmkParser* this, char* id) {
	LmkAst* ast = lmk_ast_init(LmkAstType_Namespace);
	ast->id = str_clone(id);
	ast->alias = str_clone(id);
	ast->dataType = str_clone("$std::internal::__namespace_i");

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

			// Append this to the children in the AST>
			lmk_ast_addChild(ast, result);
		}

		// Advance.
		token = lmk_parser_peek(this, 0);
	}

	// Eat the trailing EOF token->
	lmk_parser_eat(this, TokenEof, "end of the file");

	// Return the abstract syntax tree.
	return ast;	
}
#include <lmc/parser.h>
#include <lmk/alloc_tracker.h>
#include <lmk/types.h>
#include <lmk/args.h>
#include <lmc/build.h>
#include <lmk/hashtable.h>
#include <lmc/console.h>
#include <lmk/fs.h>

inline static char* get_lmk_root(LmkParser* this) {
	LmkString* path = lmk_str_init(__executablePath, true);
	size_t ending = lmk_str_lastIndexOf(path, lmk_str_init("/bin/lmc", false));

	// This is our root.
	LmkString* root = lmk_str_substring(path, 0, ending);
	char* value = lmk_str_toCString(root);

	// Free this one.
	lmk_alloc_free(__arena, root);

	// Removed all memory errors related to this one.
	return value;
}

inline static char* get_lib_path(LmkParser* this) {
	char* _root = get_lmk_root(this);
	LmkString* root =  lmk_str_init(_root, true);
	lmk_str_push(root, "/lib");
	return lmk_str_toCString(root);
}

inline static char* get_std_path(LmkParser* this) {
	char* _root = get_lmk_root(this);
	LmkString* root =  lmk_str_init(_root, true);
	lmk_str_push(root, "/std");
	return lmk_str_toCString(root);
}

inline static char* get_self_path(LmkParser* this) {
	return this->root->raw;
}

static inline void terminate_unexpected_end_of_file(LmkString* path, size_t line, size_t column) {
	__lmkPrintError(path, "Unexpected end of file", line, column, true);
}

boolean lmk_isModifierForSymbol(LmkToken* token) {
	return token->type == TokenScopeClass || token->type == TokenScopeNamespace 
		|| token->type == TokenUnsafe || token->type == TokenExternal 
		|| token->type == TokenNative || token->type == TokenStatic || token->type == TokenAsync;
}

boolean lmk_isArithmeticOperator(LmkToken* token) {
	return token->type == TokenPlus || token->type == TokenMinus 
		|| token->type == TokenDivide || token->type == TokenDivideFloor 
		|| token->type == TokenMultiply || token->type == TokenPow 
		|| token->type == TokenModulus;
}

boolean lmk_isBitwiseOperator(LmkToken* token) {
	return token->type == TokenBitwiseAnd || token->type ==  TokenBitwiseLShift ||
	token->type == TokenBitwiseXor || token->type == TokenBitwiseRShift || token->type == TokenBitwiseOr;
}

boolean lmk_isLogicalOperator(LmkToken* token)  {
	return 	token->type == TokenLogicalAnd || token->type == TokenGreater ||
	 token->type == TokenGreaterOrEqual || token->type == TokenLesser ||
	 token->type == TokenLesserOrEqual || token->type == TokenLogicalNot ||
	 token->type == TokenLogicalEquals || token->type == TokenLogicalOr ||
	 token->type == TokenInstanceOf;
}

boolean lmk_isAssignmentOperator(LmkToken* token) {
	return token->type == TokenAssignDivide || token->type == TokenAssignEqual 
	  || token->type == TokenAssignMinus || token->type == TokenAssignModulus 
	  || token->type == TokenAssignMultiply || token->type == TokenAssignPlus
	  || token->type == TokenAssignWhenNull || token->type == TokenAssignConstruct;
}

boolean lmk_isOperator(LmkToken* token) {
	return token->type == TokenAs ||  lmk_isArithmeticOperator(token) || lmk_isLogicalOperator(token) || lmk_isBitwiseOperator(token);
}

void lmk_setAliasFromContext(LmkParser* this, LmkAst* context, LmkAst* symbol) {
	// First, set up the value for this.
	LmkString* value = lmk_str_init(null, true);

	// Push the alias of the namespace first.
	lmk_str_pushString(value, context->alias);

	// If this comes from a class-like structure and the symbol is not static
	if((context-> type == AST_ClassDeclaration || context->type == AST_AttributeDeclaration ||
		context->type == AST_BaseDeclaration) && !(symbol->flags & ASTFlag_Static)) {
		lmk_str_push_char(value, '.'); // Push the distance first.	
	}

	else if(context->type == AST_FunctionDeclaration) {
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

LmkOp lmk_getMatchingOperator(TokenType token_type) {
	switch(token_type) {
		case TokenPlus: {
			return ASTOp_Addition;
		}
		
		case TokenMinus: {
			return ASTOp_Subtract;
		}

		case TokenDivide: {
			return ASTOp_Divide;
		}
		
		case TokenDivideFloor: {
			return ASTOp_DivideFloor;
		}

		case TokenMultiply: {
			return ASTOp_Multiply;
		}
		
		case TokenPow: {
			return ASTOp_RaiseToPower;
		}

		case TokenModulus: {
			return ASTOp_Modulo;
		}


		// Now... for logical operators.
		case TokenLogicalAnd: {
			return ASTOp_ConditionalAnd;
		}

		case TokenLogicalOr: {
			return ASTOp_ConditionalOr;
		}

		case TokenLogicalEquals: {
			return ASTOp_Equals;
		}

		case TokenLogicalNot: {
			return ASTOp_NotEquals;
		}

		case TokenGreater: {
			return ASTOp_Greater;
		}

		case TokenGreaterOrEqual: {
			return ASTOp_GreaterOrEqual;
		}

		case TokenLesser: {
			return ASTOp_Lesser;
		}

		case TokenLesserOrEqual: {
			return ASTOp_LesserOrEqual;
		}

		case TokenInstanceOf: {
			return ASTOp_InstanceOf;
		}



		// Now, onto bitwise operation.
		case TokenBitwiseAnd: {
			return ASTOp_And;
		}

		case TokenBitwiseLShift: {
			return ASTOp_LeftShift;
		}

		case TokenBitwiseOr: {
			return ASTOp_Or;
		}

		case TokenBitwiseRShift: {
			return ASTOp_RightShift;
		}

		case TokenBitwiseXor: {
			return ASTOp_Xor;
		}

		case TokenNot: {
			return ASTOp_Not;
		}

		case TokenAs: {
			return ASTOp_Typecast;
		}

		default: {
			return 0;
		}
	}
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

LmkToken* lmk_parser_peek(LmkParser* this, size_t ahead) {
	if((this->tokens->cursor + ahead) > this->tokens->length || (this->tokens->cursor + ahead) < 0) {
		LmkToken* last = this->tokens->raw[this->tokens->length - 1];
		terminate_unexpected_end_of_file(this->file, last->line, last->column);
	}

	return this->tokens->raw[this->tokens->cursor + ahead];
}

void lmk_parser_parseEndOfStatement(LmkParser* this) {
	lmk_parser_eat(this, TokenSemicolon, "a semicolon ';' that represents the end of this statement");
}

boolean lmk_parser_hasImportJob(LmkParser* this, LmkString* job) {
	LmkString* path = lmk_vec_next(this->importJobs);

	// While there are still import jobs to read.
	while(is_not_undefined(path)) {
		if(lmk_str_equals(path, job)) {
			// Reset the cursor
			this->importJobs->cursor = 0;
			return true;
		}

		// Move forward with it.
		path = lmk_vec_next(this->importJobs);
	}

	// Reset the cursor
	this->importJobs->cursor = 0;
	return false; // We failed.
}

int lmk_parser_addImportJob(LmkParser* this, LmkString* path) {
	lmk_vec_push(this->importJobs, path);
	return this->importJobs->length - 1;
}

void lmk_parser_closeImportJob(LmkParser* this, int id) {
	char* item = lmk_vec_itemAt(this->importJobs, id);

	if(is_undefined(item)) {
		__lmkPrintError(str_clone(__FILE__), "Internal error. Attempted to close an import job that did not exist.", __LINE__, 0, true);
	}

	// Deallocate the memory associated with this guy.
	item = undefined;
	this->importJobs->raw[id] = undefined;
}

LmkParser* lmk_parser_init(LmkString* path, LmkString* entry, LmkPackageManifest* manifest) {
	LmkParser* parser = lmk_alloc_alloc(__arena, sizeof(LmkParser));
	parser->file = entry;
	parser->currentDirectory = lmk_str_cloneString(entry);
	parser->manifest = manifest;
	parser->root = path;
	parser->main = null; // This is null.
	parser->tokens = lmk_lexer_tokenize(entry);
	parser->importJobs = lmk_vec_init(TypePointer);
	parser->namespaces = lmk_vec_init(TypePointer);
	return parser;
}

LmkAst* lmk_parser_getImport(LmkParser* this, LmkString* id) {
	for(
		LmkAst* child = lmk_vec_next(this->namespaces);
		is_not_undefined(child);
		child = lmk_vec_next(this->namespaces)
	) {
		if(lmk_str_equals(child->alias, id) || lmk_str_equals(child->id, id)) {
			return child;
		} 
	}

	return null;
}

void lmk_parser_addImport(LmkParser* this, LmkAst* namespace) {
	if(is_not_undefined(lmk_parser_getImport(this, namespace->alias))) {
		LmkToken* token = lmk_parser_peek(this, -1);
		char buffer[1024];
		snprintf(buffer, 1024, "Unexpected duplicate import of the namespace '%s'. This namespace has already been imported before so it was unexpected that you import it again.", namespace->alias->raw);
		__lmkPrintWarning(this->file->raw, buffer, token->line, token->column);
		return;
	}

	//* Finally, NOW you can push it.
	lmk_vec_push(this->namespaces, namespace);
}

LmkAst* lmk_parser_parseIncludeFromStd(LmkParser* this, LmkAst* context, LmkString* given) {
	char* std = get_std_path(this);
	LmkString* copy = lmk_str_cloneString(given);

	//? If the standard library path does not exist...
	if(!lmk_dirExists(std)) {
		__lmkPrintError(str_clone(std), "Could not find the standard library. This is a critical error hence compilation would be aborted.", 0, 0, true);
	}

	//* We begin to build the path to this namespace.
	LmkString* path = lmk_str_init(std, true);
	lmk_str_replace(copy, str_clone("std:"), str_clone("/")); // Reduce this to nothingness
	lmk_str_push(copy, ".lmk"); // Add the suffix path.
	lmk_str_pushString(path, copy); // Append this to the tail of the file.

	// Just to check.
	if(!lmk_fileExists(path->raw)) {
		LmkToken* token = this->tokens->raw[this->tokens->cursor - 1];
		char buffer[1024];
		snprintf(buffer, 1024, "Bad import. The specified import file (which is '%s') does not exist.", path->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Since the imported file actually exists...
	Vec(LmkToken*)* oldTokens = this->tokens;
	LmkString* oldFile = this->file;
	LmkString* oldCd = this->currentDirectory;

	// This is fair enough
	LmkString* namespaceId = lmk_str_cloneString(given);
	lmk_str_replace(namespaceId, str_clone(":"), str_clone("::"));
	lmk_str_replace(namespaceId, str_clone("/"), str_clone("::"));
	lmk_str_replace(namespaceId, str_clone(".lmk"), str_clone(""));

	LmkAst* namespace = lmk_parser_getImport(this, namespaceId);

	//? If we have already imported this namespace beforehand.
	if(is_not_undefined(namespace)) {
		__lmkPrintInternalWarning(namespaceId->raw, "Skipping an import because this import has already been made at this scope.");
		this->file = oldFile; // Restore our files to the previous state.
		this->tokens = oldTokens; // Restore our tokens to the previous state.
		this->currentDirectory = oldCd; // Restore our current working directory.
		return namespace;
	}

	//* First, set this up for the next file.
	this->file = path;
	namespace = lmk_parser_parse(this, namespaceId); // Next, parse the file in question.

	//! Did we parse it?
	if(is_undefined(namespace)) {
		LmkToken* token = lmk_parser_peek(this, -1);
		__lmkPrintError(path, "Unable to parse a namespace from the standard library.", token->line, token->column, true);
	}

	// Restore our previous state.
	this->file = oldFile; // Restore our files to the previous state.
	this->tokens = oldTokens; // Restore out tokens to the previous state.
	this->currentDirectory = oldCd; // Restore our current working directory.

	// Return the namespace.
	return namespace;
}

LmkAst* lmk_parser_parseIncludeFromSelf(LmkParser* this, LmkAst* context, LmkString* given) {
	char* root = get_self_path(this);
	LmkString* copy = lmk_str_cloneString(given);

	//? If the standard library path does not exist...
	if(!lmk_dirExists(root)) {
		__lmkPrintError(str_clone(root), "Could not find the sources directory. This is a critical error hence compilation would be aborted.", 0, 0, true);
	}

	//* We begin to build the path to this namespace.
	LmkString* path = lmk_str_init(root, true);
	lmk_str_replace(copy, str_clone("self:"), str_clone("/src/")); // Reduce this to nothingness
	lmk_str_push(copy, ".lmk"); // Add the suffix path.
	lmk_str_pushString(path, copy); // Append this to the tail of the file.

	// Just to check.
	if(!lmk_fileExists(path->raw)) {
		LmkToken* token = this->tokens->raw[this->tokens->cursor - 1];
		char buffer[1024];
		snprintf(buffer, 1024, "Bad import. The specified import file (which is '%s') does not exist.", path->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Since the imported file actually exists...
	Vec(LmkToken*)* oldTokens = this->tokens;
	LmkString* oldFile = this->file;
	LmkString* oldCd = this->currentDirectory;

	// This is fair enough
	LmkString* namespaceId = lmk_str_cloneString(given);
	lmk_str_replace(namespaceId, str_clone(":"), str_clone("::"));
	lmk_str_replace(namespaceId, str_clone("/"), str_clone("::"));
	lmk_str_replace(namespaceId, str_clone(".lmk"), str_clone(""));

	// Did we find the namespace?
	LmkAst* namespace = lmk_parser_getImport(this, namespaceId);

	//? If we have already imported this namespace beforehand.
	if(is_not_undefined(namespace)) {
		__lmkPrintInternalWarning(namespaceId->raw, "Skipping an import because this import has already been made at this scope.");
		this->file = oldFile; // Restore our files to the previous state.
		this->tokens = oldTokens; // Restore out tokens to the previous state.
		this->currentDirectory = oldCd; // Restore our current working directory.
		return namespace;
	}

	//* First, set this up for the next file.
	this->file = path;
	namespace = lmk_parser_parse(this, namespaceId); // Next, parse the file in question.

	//! Did we parse it?
	if(is_undefined(namespace)) {
		LmkToken* token = lmk_parser_peek(this, -1);
		__lmkPrintError(path, "Unable to parse a namespace from the standard library.", token->line, token->column, true);
	}

	// Restore our previous state.
	this->file = oldFile; // Restore our files to the previous state.
	this->tokens = oldTokens; // Restore out tokens to the previous state.
	this->currentDirectory = oldCd; // Restore our current working directory.

	// Return the namespace.
	return namespace;	
}

LmkAst* lmk_parser_parseIncludeFromLibrary(LmkParser* this, LmkAst* context, LmkString* given) {
	char* root = get_lib_path(this);

	//? If the standard library path does not exist...
	if(!lmk_dirExists(root)) {
		__lmkPrintError(str_clone(root), "Could not find the directory for third party libraries. This is a critical error hence compilation would be aborted.", 0, 0, true);
	}

	int index = lmk_str_firstIndexOf(given, str_clone(":")); 
	LmkString* dependency = lmk_str_substring(given, 0, index);
	LmkString* file = lmk_str_substring(given, index + 1, -1);

	// Let's see the name of the dependency.
	LmkPackageDependency* resolved = lmk_manifest_getDependency(this->manifest, dependency);
	
	//? If this was not added as a dependency from the get go...
	if(is_undefined(resolved)) {
		LmkToken* token = lmk_parser_peek(this, -1);
		char buffer[1024];
		snprintf(buffer, 1024, "The application '%s' has no such dependency '%s'. You are not allowed to import from a library which was not explicitly described as a dependency.", this->manifest->name->raw, dependency->raw);
		__lmkPrintError(context->source, buffer, token->line, token->column, true);
	}

	//* Since, we found the dependency, its time to build the path to this namespace.
	LmkString* path = lmk_str_init(root, true);
	lmk_str_push_char(path, '/');
	lmk_str_pushString(path, dependency);
	lmk_str_push_char(path, '/');
	lmk_str_pushString(path, str_fromInt(resolved->versionCode, 10));

	//* At this point in time, we have found the root directory of our library.
	LmkString* libraryRoot = lmk_str_cloneString(path);

	//* Get the manifest for this dependency.
	LmkPackageManifest* libraryManifest = lmk_manifest_parse(lmk_str_cloneString(libraryRoot));

	//* Moving on, we finish building our source file.
	lmk_str_push(path, "/src/");
	lmk_str_pushString(path, file); // Push the file that the implementation requested.
	lmk_str_push(path, ".lmk"); // Add the suffix path.

	// Just to check.
	if(!lmk_fileExists(path->raw)) {
		LmkToken* token = lmk_parser_peek(this, -1);
		char buffer[1024];
		snprintf(buffer, 1024, "Bad import. The specified import file (which is '%s') does not exist.", path->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	// Since the imported file actually exists...
	Vec(LmkToken*)* oldTokens = this->tokens;
	LmkString* oldFile = this->file;
	LmkString* oldRoot = this->root;
	LmkPackageManifest* oldManifest = this->manifest;
	LmkString* oldCd = this->currentDirectory;

	// This is fair enough
	LmkString* namespaceId = lmk_str_cloneString(given);
	lmk_str_replace(namespaceId, str_clone(":"), str_clone("::"));
	lmk_str_replace(namespaceId, str_clone("/"), str_clone("::"));
	lmk_str_replace(namespaceId, str_clone(".lmk"), str_clone(""));

	// Did we find the namespace?
	LmkAst* namespace = lmk_parser_getImport(this, namespaceId);

	//? If we have already imported this namespace beforehand.
	if(is_not_undefined(namespace)) {
		__lmkPrintInternalWarning(namespaceId->raw, "Skipping an import because this import has already been made at this scope.");
		this->file = oldFile; // Restore our files to the previous state.
		this->tokens = oldTokens; // Restore our tokens to the previous state.
		this->root = oldRoot; // Restore our root directory to its previous state.
		this->manifest = oldManifest; // Restore out manifest to its previous state.
		this->currentDirectory = oldCd; // Restore our current working directory.
		return namespace;
	}

	//* First, set this up for the next file.
	this->file = path;
	this->manifest = libraryManifest;
	this->root = libraryRoot;
	namespace = lmk_parser_parse(this, namespaceId); // Next, parse the file in question.

	//! Did we parse it?
	if(is_undefined(namespace)) {
		LmkToken* token = lmk_parser_peek(this, -1);
		__lmkPrintError(path, "Unable to parse a namespace from the standard library.", token->line, token->column, true);
	}

	// Restore our previous state.
	this->file = oldFile; // Restore our files to the previous state.
	this->tokens = oldTokens; // Restore our tokens to the previous state.
	this->root = oldRoot; // Restore our root directory to its previous state.
	this->manifest = oldManifest; // Restore out manifest to its previous state.
	this->currentDirectory = oldCd; // Restore our current working directory.

	// Return the namespace.
	return namespace;	
}

LmkAst* lmk_parser_parseRelativeImport(LmkParser* this, LmkAst* context, LmkString* given) {
	LmkString* path = lmk_str_init(null, true);
	lmk_str_pushString(path, this->currentDirectory);
	lmk_str_push_char(path, '/');
	lmk_str_pushString(path, given);
	lmk_str_push(path, ".lmk"); // Add the suffix path.

	// First, save our path here
	LmkString* __path = path;
	path = lmk_getNormalizedPath(path->raw); // Get the normalized path.

	//* Deallocate this
	lmk_alloc_free(__arena, __path);

	// Just to check.
	if(!lmk_fileExists(path->raw)) {
		LmkToken* token = this->tokens->raw[this->tokens->cursor - 1];
		char buffer[1024];
		snprintf(buffer, 1024, "Bad import. The specified import file (which is '%s') does not exist.", path->raw);
		__lmkPrintError(this->file, buffer, token->line, token->column, true);
	}

	//* Keep the state of the older things.
	Vec(LmkToken*)* oldTokens = this->tokens;
	LmkString* oldFile = this->file;
	LmkString* oldCd = this->currentDirectory;

	LmkString* namespaceId = lmk_str_cloneString(path);

	//* Build the absolute path up to the source root.
	LmkString* changed = lmk_str_cloneString(this->root);
	lmk_str_push(changed, "/src");

	//* Swap out the absolute path + source root for the manifest name
	lmk_str_replace(namespaceId, changed, this->manifest->name);

	// Deallocate this one.
	lmk_alloc_free(__arena, changed);

	// Replace the others.
	lmk_str_replace(namespaceId, str_clone(":"), str_clone("::"));
	lmk_str_replace(namespaceId, str_clone("/"), str_clone("::"));
	lmk_str_replace(namespaceId, str_clone(".lmk"), str_clone(""));

	// Did we find the namespace?
	LmkAst* namespace = lmk_parser_getImport(this, namespaceId);

	//? If we have already imported this namespace beforehand.
	if(is_not_undefined(namespace)) {
		__lmkPrintInternalWarning(namespaceId->raw, "Skipping an import because this import has already been made at this scope.");
		this->file = oldFile; // Restore our files to the previous state.
		this->tokens = oldTokens; // Restore out tokens to the previous state.
		this->currentDirectory = oldCd; // Restore our current working directory.
		return namespace;
	}

	//* First, set this up for the next file.
	this->file = path;
	namespace = lmk_parser_parse(this, namespaceId); // Next, parse the file in question.

	//! Did we parse it?
	if(is_undefined(namespace)) {
		LmkToken* token = lmk_parser_peek(this, -1);
		__lmkPrintError(path, "Unable to parse a namespace from the standard library.", token->line, token->column, true);
	}

	// Restore our previous state.
	this->file = oldFile; // Restore our files to the previous state.
	this->tokens = oldTokens; // Restore out tokens to the previous state.
	this->currentDirectory = oldCd; // Restore our current working directory.

	// Return the namespace.
	return namespace;		
}

// This is fair game.
void lmk_parser_parseInclude(LmkParser* this, LmkAst* context) {
	// First, eat the include token.
	lmk_parser_eat(this, TokenInclude, "the 'import' symbol to indicate the start of an import.");	

	// Next, we fetch the URI of the imported namespace.
	LmkToken* token = lmk_parser_eat(this, TokenLiteralString, "a string literal that denotes the URI or path of the imported namespace.");

	// This is this token's path.
	LmkString* path = token->value;

	// The identifier of the import job we are running
	int jobId = 0;

	//? If this is the main namespace....
	if(str_equals(path, "self://main")) {
		__lmkPrintError(this->file, "Illegal import instruction. No namespace is authorized to import the main namespace.", token->line, token->column, true);
	}

	//? If there is an import job running for this particular dude
	if(lmk_parser_hasImportJob(this, path)) {
		__lmkPrintInternalWarning(lmk_str_toCString(path), "Found an infinitely recursive dependency. This means that this was imported while an import job was already runnning for it.");
	}

	//* Now we can add the import job.
	jobId = lmk_parser_addImportJob(this, path);

	// The namespace we've imported.
	LmkAst* namespace = null;

	//? If this is an import form the standard library...
	if(lmk_str_startsWith(path, str_clone("std:"))) {
		namespace = lmk_parser_parseIncludeFromStd(this, context, path);
	}

	// If this is an import from the same project...
	else if(lmk_str_startsWith(path, str_clone("self:"))) {
		namespace = lmk_parser_parseIncludeFromSelf(this, context, path);
	}

	// If this is an import from a dependency...
	else if(lmk_str_contains(path, str_clone(":"))) {
		namespace = lmk_parser_parseIncludeFromLibrary(this, context, path);
	}

	// Treat this like a relative import.
	else {
		namespace = lmk_parser_parseRelativeImport(this, context, path);
	}

	// Look at the next token.
	token = lmk_parser_peek(this, 0);

	//* If this is an aliased import.
	if(token->type == TokenAs) {
		//* Eat the `as` token.
		lmk_parser_eat(this, TokenAs, "the `as` token before specifying the identifier you wish to use as the alias for this import.");

		//* Eat the identifier in question.
		token = lmk_parser_eat(this, TokenIdentifier, "an identifier you wish to use for this aliased import.");

		//* We do this.
		namespace->id = token->value;
		namespace->scope |= ASTScope_Internal; // This cannot be accessed by other namespaces.
		namespace->line = token->line;
		namespace->column = token->column;

		//* This is fair enough, add it to the namespace as an import.
		lmk_ast_addChild(context, namespace);

		//* Now add this import to the symbol table.
		lmk_table_insert(__compiler->symbolTable, namespace->id, TypeString, (LmkMapValue) {.as_ref = namespace->id});
	}

	else {
		//* Push this AST to the list of namespaces we have come across.
		lmk_parser_addImport(this, namespace);
	}

	// When you are done, dispose of the import job.
	lmk_parser_closeImportJob(this, jobId);

	// This is fine.
	lmk_parser_parseEndOfStatement(this); // Throw away the semicolon as well.
}

void lmk_parser_parseSpecificImport(LmkParser* this, LmkAst* context) {
	// First, eat the include token.
	lmk_parser_eat(this, TokenFrom, "the 'from' symbol to indicate the start of a relative import");

	// Next, we fetch the URI of the imported namespace.
	LmkToken* token = lmk_parser_eat(this, TokenLiteralString, "a string literal that denotes the URI or path of the imported namespace.");

	// This is this token's path.
	LmkString* path = token->value;

	// The identifier of the import job we are running
	int jobId = 0;

	//? If this is the main namespace....
	if(str_equals(path, "self://main")) {
		__lmkPrintError(this->file, "Illegal import instruction. No namespace is authorized to import the main namespace.", token->line, token->column, true);
	}

	//? If there is an import job running for this particular dude
	if(lmk_parser_hasImportJob(this, path)) {
		__lmkPrintInternalWarning(lmk_str_toCString(path), "Found an infinitely recursive dependency. This means that this was imported while an import job was already runnning for it.");
	}

	//* Now we can add the import job.
	jobId = lmk_parser_addImportJob(this, path);

	// The namespace we've imported.
	LmkAst* namespace = null;

	//? If this is an import form the standard library...
	if(lmk_str_startsWith(path, str_clone("std:"))) {
		namespace = lmk_parser_parseIncludeFromStd(this, context, path);
	}

	// If this is an import from the same project...
	else if(lmk_str_startsWith(path, str_clone("self:"))) {
		namespace = lmk_parser_parseIncludeFromSelf(this, context, path);
	}

	// If this is an import from a dependency...
	else if(lmk_str_contains(path, str_clone(":"))) {
		namespace = lmk_parser_parseIncludeFromLibrary(this, context, path);
	}

	// Treat this like a relative import.
	else {
		namespace = lmk_parser_parseRelativeImport(this, context, path);
	}

	//* Next, consume the left parenthesis token.
	lmk_parser_eat(this, TokenLParen, "a left parenthesis '(' to indicate the start of the import lists for this from ... import (...) expression.");

	// Look ahead of the curve.
	token = lmk_parser_peek(this, 0);

	//* While this is not the end of the import list
	while(token->type != TokenRParen) {
		LmkToken* ahead = lmk_parser_peek(this, 1);

		//* If what comes next is a template or a parenthesis...
		if(ahead->type == TokenLesser || ahead->type == TokenLParen) {
			//* First, parse the function identifier.
			LmkFunctionId* fnId = lmk_parser_parseFunctionId(this, context);

			//* Next... use this to look for a function with the ID given in the specified namespace.
			LmkAst* ast = lmk_ast_getFunctionById(namespace, fnId, false);

			//! If this was not found...
			if(is_undefined(ast)) {
				char buffer[1024];
				snprintf(buffer, 1024, "The namespace '%s' has no member function with the UID '%s'.", namespace->alias->raw, fnId->full->raw);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			//! Assert that this function can be imported.
			if(ast->scope & ASTScope_Internal) {
				char buffer[1024];
				snprintf(buffer, 1024, "The namespace '%s' has no static member named '%s'. This might be because the namespace either contains no such definitions or this member is private. Are you a Pervert? 👀", lmk_str_toCString(ast->context->alias), lmk_str_toCString(ast->id));
				printf("Failed: '%c%c' && ('%s' === '%s') from  %s\n",
					ast->scope & ASTScope_Internal ? 'i' : 'd',
					ast->scope & ASTScope_Public ? 'p' : ast->scope & ASTScope_Classified ? 'c' : ast->scope & ASTScope_Exclusive? 'e' : '?',
					lmk_str_toCString(ast->context->alias), "<anonymous>", lmk_str_toCString(ast->alias)
				);
				LmkToken* token = lmk_parser_peek(this, 0);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			//* If you found it, push this AST to the top of the namespace.
			lmk_ast_addChild(context, ast);
		}

		//* Since this is not a function, look for something else.
		else {
			token = lmk_parser_eat(this, TokenIdentifier, "an identifier denoting the name of the class, enum, attribute, or global you wish to import from this namespace");
			LmkAst* ast = lmk_ast_getChild(namespace, token->value, false);

			//! If this was not found...
			if(is_undefined(ast)) {
				char buffer[1024];
				snprintf(buffer, 1024, "The namespace '%s' has no member class, enum, attribute, or global with the UID '%s'.", namespace->alias->raw, token->value->raw);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			//! Assert that this symbol can be imported.
			if(ast->scope & ASTScope_Internal) {
				char buffer[1024];
				snprintf(buffer, 1024, "The namespace '%s' has no static member named '%s'. This might be because the namespace either contains no such definitions or this member is private. Are you a Pervert? 👀", lmk_str_toCString(ast->context->alias), lmk_str_toCString(ast->id));
				printf("Failed: '%c%c' && ('%s' === '%s') from  %s\n",
					ast->scope & ASTScope_Internal ? 'i' : 'd',
					ast->scope & ASTScope_Public ? 'p' : ast->scope & ASTScope_Classified ? 'c' : ast->scope & ASTScope_Exclusive? 'e' : '?',
					lmk_str_toCString(ast->context->alias), "<anonymous>", lmk_str_toCString(ast->alias)
				);
				LmkToken* token = lmk_parser_peek(this, 0);
				__lmkPrintError(this->file, buffer, token->line, token->column, true);
			}

			//* If you found it, push this AST to the top of the namespace.
			lmk_ast_addChild(context, ast);
		}

		//* Look at the next token.
		token = lmk_parser_peek(this, 0);

		//* If this is not a right parenthesis...
		if(token->type != TokenRParen) {
			//* Then it shall be a comma
			lmk_parser_eat(this, TokenComma, "a comma to separate the symbols you are importing from the namespace");
			token = lmk_parser_peek(this, 0); // Advance once more.
		}
	}

	// Something like this.
	lmk_parser_eat(this, TokenRParen, "a right parenthesis to end this lad.");

	// When you are done, dispose of the import job.
	lmk_parser_closeImportJob(this, jobId);

	// This is fine.
	lmk_parser_parseEndOfStatement(this); // Throw away the semicolon as well.
}

// Parse a namespace.
LmkAst* lmk_parser_parse(LmkParser* this, LmkString* id) {
	// This is the current directory.
	this->currentDirectory = lmk_str_substring(this->file, 0, lmk_str_lastIndexOf(this->file, str_clone("/")));

	// Build the namespace.
	LmkAst* ast = lmk_ast_init(AST_Namespace, null, 1, 1, this->file);
	this->tokens = lmk_lexer_tokenize(this->file);

	// Now... to parse the code that resides inside of the namespace.
	ast->alias = lmk_str_cloneString(id);

	// Put this in the symbol table.
	lmk_table_insert(__compiler->symbolTable, ast->alias, TypeString, (LmkMapValue) {.as_ref = ast->alias});

	// Now... let us see.
	LmkToken* token = lmk_parser_peek(this, 0);

	// Now... we check the token's type.
	while(token->type != TokenEof) {
		if(token->type == TokenInclude) {
			lmk_parser_parseInclude(this, ast);
		}

		else if(token->type == TokenFrom) {
			lmk_parser_parseSpecificImport(this, ast);
		}

		else if(token->type == TokenUse) {
			lmk_parser_parseBaseImplementation(this, ast);
		}

		else {
			// Add this token to the namespace.
			LmkAst* child = lmk_parse_statementInNamespace(this, ast);

			// Now, if this is undefined, we shout.
			if(is_undefined(child)) {
				__lmkPrintError(this->file, "Error: unexpected null response while parsing an namespace " __FILE__, token->line, token->column, true);
			}

			// Now, we can go on.
			lmk_ast_addChild(ast, child);
		}

		token = lmk_parser_peek(this, 0);
	}

	// At the end of it... we can return the ast;
	return ast;
}
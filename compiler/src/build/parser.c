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
	return root->raw;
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
	lmk_parser_eat(this, TokenInclude, "an 'import' symbol to indicate the start of an import.");	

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

	// When you are done, dispose of the import job.
	lmk_parser_closeImportJob(this, jobId);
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

		}

		else if(token->type == TokenUse) {

		}

		else {
			// Add this token to the namespace.
			LmkAst* child = lmk_parse_statementInNamespace(this, ast);

			// Now, we can go on.
			lmk_ast_addChild(ast, child);
		}

		token = lmk_parser_peek(this, 0);
	}

	//* Push this AST to the list of namespaces we have come across.
	lmk_vec_push(this->namespaces, ast);

	// At the end of it... we can return the ast;
	return ast;
}
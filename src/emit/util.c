#include <lmk/fs.h>
#include <lmc/build.h>
#include <unistd.h>
#include <lmc/emit.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <lmk/alloc_tracker.h>
#include <lmc/console.h>

static inline LmkString* lmk_compiler_findMainFile(LmkAst* main) {
	LmkString* mainFile = lmk_str_cloneString(__compiler->workingDirectory);
	lmk_str_push(mainFile, "/dist/");
	lmk_str_pushString(mainFile, lmk_emit_getIdentifier(main));
	lmk_str_push(mainFile, ".lmk.c");
	return mainFile;
}

LmkFunctionId* lmk_fnId_init() {
	LmkFunctionId* value = lmk_alloc_alloc(__arena, sizeof(LmkFunctionId));
	value->constructor = false;
	value->params = lmk_vec_init(TypePointer);
	value->signature = null;
	value->tag = null;
	value->template = null;
	return value;
}

static inline LmkAst* lmk_compiler_findMainFunction(LmkASTOptimizer* this, LmkAst* main) {
	LmkFunctionId* id = lmk_fnId_init();
	id->tag = str_clone("main");
	id->signature = str_clone("fn(mut std::sys::env::Environment)");

	// What we found.
	LmkAst* found =  lmk_emit_locateFunction(this, main, id);

	//? If what we found is not an exported function...
	if(is_not_undefined(found) && ((found->flags & ASTFlag_Exported) == ASTFlag_Exported || !str_equals(lmk_getDataType(this, this->parser, found)->id, "fn"))) {
		return null;
	}

	// Return this.
	return found;
}

static inline LmkAst* lmk_compiler_findOnPanicFunction(LmkASTOptimizer* this, LmkAst* main) {
	LmkFunctionId* id = lmk_fnId_init();
	id->tag = str_clone("onPanic");
	id->signature = str_clone("fn(std::lmk::result::Error)");

	// What we found.
	LmkAst* found =  lmk_emit_locateFunction(this, main, id);

	//? If what we found is not an exported function...
	if(is_not_undefined(found) && ((found->flags & ASTFlag_Exported) != ASTFlag_Exported || !str_equals(lmk_getDataType(this, this->parser, found)->id, "boolean"))) {
		return null;
	}

	// Return this.
	return found;
}

static inline LmkAst* lmk_compiler_findawaitThreadFunction(LmkASTOptimizer* this, LmkAst* main) {
	LmkFunctionId* id = lmk_fnId_init();
	id->tag = str_clone("awaitThread");
	id->signature = str_clone("fn(std::task::runnable::Thread)");

	// What we found.
	LmkAst* found =  lmk_emit_locateFunction(this, main, id);

	//? If what we found is not an exported function or does not have the type boolean.
	if(is_not_undefined(found) && ((found->flags & ASTFlag_Exported) != ASTFlag_Exported || !str_equals(lmk_getDataType(this, this->parser, found)->id, "boolean"))) {
		return null;
	}

	// Return this.
	return found;
}

LmkAst* lmk_emit_locateFunction(LmkASTOptimizer* this, LmkAst* parent, LmkFunctionId* id) {
	// This the list of children.
	Vec(LmkAst*)* children = null;

	if(parent->type == AST_Namespace) {
		children = parent->value.asNamespace->children;
	}

	else if(parent->type == AST_BaseDeclaration) {
		children = parent->value.asBase->functions;
	}

	else if(parent->type == AST_ClassDeclaration) {
		children = parent->value.asClass->children;
	}

	else if(parent->type == AST_EnumDeclaration) {
		children = parent->value.asEnum->children;
	}
	
	else {
		__lmkPrintError(parent->source, "Unexpected attempt to locate a function inside of something at compile time.", parent->line, parent->column, true);
	}

	LmkParser* parser = this->parser;

	// This is fair enough.
	// If this was not found, break.
	if(is_undefined(children)) {
		return null;
	}

	//? Check each child in this parent to see if it contains our kini.
	for(int i = 0; i < children->length; i++) {
		// Fetch this child.
		LmkAst* child = lmk_vec_itemAt(children, i);

		// Yeah, then we check this.
		if(child->type == AST_FunctionDeclaration && lmk_str_equals(child->id, id->tag)) {
			// Match this against what we expect.
			LmkAst* ast = lmk_opt_matchPureFunction(this, parser, child, id);

			//? If this is the function we are looking for.
			if(is_not_undefined(ast)) {
				return ast;
			}
		}

		else if(child->type == AST_VariableDeclaration && lmk_str_equals(child->id, id->tag)) {
			// Match this against what we expect.
			LmkAst* ast = lmk_opt_matchVariadicFunction(this, parser, child, id);

			//? If this is the function we are looking for.
			if(is_not_undefined(ast)) {
				return ast;
			}
		}

		else if(child->type == AST_ClassDeclaration && lmk_str_equals(child->id, id->tag)) {
			LmkAst* ast = lmk_opt_matchConstructorFunction(this, parser, child, id);

			//? If this is the function we are looking for.
			if(is_not_undefined(ast)) {
				return ast;
			}
		}
	}

	return null;
}

void lmk_emit_typeTable(LmkAst* main) {
	//* Now let us add the main function and static initializers
	LmkString* mainTargetFile = lmk_compiler_findMainFile(main);

	// Open this file in append and write-only
	int file = open(lmk_str_toCString(mainTargetFile), O_APPEND | O_WRONLY);

	//? If this has not opened.
	if(!file) {
		printf("Bruh!\n");
		exit(1);
	}

	// First, fetch the saved types.
	LmkHashTable* types = lmk_emit_getSavedTypes();
	LmkString* value = lmk_str_init("\nstatic inline void $___lmk_rt_initTypeTable() {\n", true);

	// First, initialize the type table.
	lmk_str_push(value, "\t// First, initialize the type table itself\n");
	lmk_str_push(value, "\t$typeTable = lmk_table_init(");
	lmk_str_pushString(value, str_fromInt(types->length, 10));
	lmk_str_push(value, ");\n\n");

	// Next, add a comment talking about what comes next. 
	lmk_str_push(value, "\t// Finally, add each type declared to this place.\n");

	// Now, for each type in the type table...
	for(int i = 0; i < types->size; i++) {
		// Get the entry in focus.
		LmkKeyPair* entry = types->entries[i];

		// If this is unclear, forge ahead.
		if(is_undefined(entry)) {
			continue;
		}

		// Since we found the entry in question.
		LmkTypeMetadata* meta = entry->value.as_ref;
		LmkString* typeCode = str_fromInt(meta->code, 10);

		// Now, we can emit the information stored in each type.
		lmk_str_push(value, "\tlmk_table_set($typeTable, ");
		lmk_str_pushString(value, typeCode);
		lmk_str_push(value, ", lmk_type_init(\"");
		lmk_str_pushString(value, meta->alias);
		lmk_str_push(value,  "\", ");
		lmk_str_pushString(value, str_fromInt(meta->alias->length, 10));
		lmk_str_push(value, ", ");
		lmk_str_pushString(value, typeCode);
		lmk_str_push(value, "));\n");
	}

	// Finally, close this function.
	lmk_str_push(value, "}\n");

	// Now, write this out to the file and then close the file.
	write(file, value->raw, value->length);

	// Close this file.
	close(file);
}

void lmk_emit_staticInitializers(LmkAst* main) {
	//* Now let us add the main function and static initializers
	LmkString* mainTargetFile = lmk_compiler_findMainFile(main);

	// Open this file in append and write-only
	int file = open(lmk_str_toCString(mainTargetFile), O_APPEND | O_WRONLY);

	//? If this has not opened.
	if(!file) {
		printf("Bruh!\n");
		exit(1);
	}


	lmk_str_push(statics, "}\n");
	write(file, statics->raw, statics->length);
	close(file);
}

void lmk_emit_onPanicStub(LmkASTOptimizer* this, LmkAst* main) {
	//* First, we try to find the original.
	LmkAst* original = lmk_compiler_findOnPanicFunction(this, main);

	//* If we found it...
	if(is_not_undefined(original)) {
		return;
	}

	//* Now let us add the main function and static initializers
	LmkString* mainTargetFile = lmk_compiler_findMainFile(main);

	// Open this file in append and write-only
	int file = open(lmk_str_toCString(mainTargetFile), O_APPEND | O_WRONLY);

	//? If this has not opened.
	if(!file) {
		printf("Bruh!\n");
		exit(1);
	}

	// Next, we build the type initialization runtime function.
	LmkString* mainC = lmk_str_init("\nstd_lmk_boolean onPanic(", true);

	// Look for the Error class.
	LmkAst* errorClass = lmk_parser_getClassDeclaration(this->parser, main, str_clone("Error"));

	//? If we did not find the error class.
	if(is_undefined(errorClass)) {
		__lmkPrintError(main->source, "Trying to emit stub onPanic function but could not find the Error class.", 1, 1, true);
	}

	// Add that there.
	lmk_str_pushString(mainC, lmk_emit_typeIdentifier(errorClass));

	// Add this to close.
	lmk_str_push(mainC, " error){\n");

	// Add this to close.
	lmk_str_push(mainC, "\treturn false;\n");

	// Close this function.
	lmk_str_push(mainC, "}\n"); 

	// Now, write this out to the file and then close the file.
	write(file, mainC->raw, mainC->length);

	// Close this file.
	close(file);
}

void lmk_emit_awaitThreadStub(LmkASTOptimizer* this, LmkAst* main) {
	//* First, we try to find the original.
	LmkAst* original = lmk_compiler_findawaitThreadFunction(this, main);

	//* If we found it...
	if(is_not_undefined(original)) {
		return;
	}

	//* Now let us add the main function and static initializers
	LmkString* mainTargetFile = lmk_compiler_findMainFile(main);

	// Open this file in append and write-only
	int file = open(lmk_str_toCString(mainTargetFile), O_APPEND | O_WRONLY);

	//? If this has not opened.
	if(!file) {
		printf("Bruh!\n");
		exit(1);
	}

	// Next, we build the type initialization runtime function.
	LmkString* mainC = lmk_str_init("\nstd_lmk_boolean awaitThread(", true);

	// Look for the Error class.
	LmkAst* threadClass = lmk_parser_getClassDeclaration(this->parser, main, str_clone("Thread"));

	//? If we did not find the error class.
	if(is_undefined(threadClass)) {
		__lmkPrintError(main->source, "Trying to emit stub awaitThread function but could not find the Thread class.", 1, 1, true);
	}

	// Add that there.
	lmk_str_pushString(mainC, lmk_emit_typeIdentifier(threadClass));

	// Add this to close.
	lmk_str_push(mainC, " thread){\n");

	// Add this to close.
	lmk_str_push(mainC, "\treturn false;\n");

	// Close this function.
	lmk_str_push(mainC, "}\n"); 

	// Now, write this out to the file and then close the file.
	write(file, mainC->raw, mainC->length);

	// Close this file.
	close(file);
}

void lmk_emit_mainFunction(LmkASTOptimizer* this, LmkAst* main) {
	//* Now let us add the main function and static initializers
	LmkString* mainTargetFile = lmk_compiler_findMainFile(main);

	// Open this file in append and write-only
	int file = open(lmk_str_toCString(mainTargetFile), O_APPEND | O_WRONLY);

	//? If this has not opened.
	if(!file) {
		printf("Bruh!\n");
		exit(1);
	}

	// Next, we build the type initialization runtime function.
	LmkString* mainC = lmk_str_init("\nint main(int argc, char** args) {\n", true);

	// First, initialize the typeTable and the statics.
	lmk_str_push(mainC, "\t// First, initialize the runtime necessities in this Landmark app.\n");
	lmk_str_push(mainC, "\t$__allocTracker = lmk_alloc_new(); // Initialize the allocation tracker\n");
	lmk_str_push(mainC, "\t$__static = lmk_lifetime_init(); // Initialize the static lifetime\n");
	lmk_str_push(mainC, "\t$objectCount = 0; // Initialize the static lifetime\n\n");

	// Second, initialize the type table.
	lmk_str_push(mainC, "\t// Second, initialize the type table in this Landmark app.\n");
	lmk_str_push(mainC, "\t$___lmk_rt_initTypeTable();\n\n");

	// Third, call the initialize static function.
	lmk_str_push(mainC, "\t// Third, initialize the static variables in this Landmark app.\n");
	lmk_str_push(mainC, "\t$___lmk_rt_initStatic();\n\n");

	// Fourth, build the environment, find the main function, and then call it appropriately.
	lmk_str_push(mainC, "\t// Fourth, execute the main function.\n");
	lmk_str_push_char(mainC, '\t'); // Push a single tab character.

	// Next, we find the main function itself.
	LmkAst* mainFn = lmk_compiler_findMainFunction(this, main);

	//? If we could not find the main function...
	if(is_undefined(mainFn)) {
		__lmkPrintError(mainTargetFile, "Unable to locate the main function inside the main namespace. The expected signature of the main function should be fn(mut std::sys::env::Environment) and it is not allowed to be an exported function.", 1, 1, true);
	}

	// Now, it is time to emit the push call
	lmk_str_pushString(mainC, lmk_emit_getIdentifier(mainFn));
	lmk_str_push(mainC, "(__lmk_prepareEnvironment(argc, args));\n\n");

	// Last, clean out the type table.
	lmk_str_push(mainC, "\t// Next, deallocate the type table\n");
	lmk_str_push(mainC, "\tlmk_table_deallocate($typeTable);\n\n");

	// Last, clean out the static lifetime.
	lmk_str_push(mainC, "\t// In conclusion, clean for the static lifetime\n");
	lmk_str_push(mainC, "\tlmk_lifetime_deallocate($__static);\n\n");

	// Next, close this up.
	lmk_str_push(mainC, "\t// Last, if you made it this far, then I suppose we can exit without errors.\n");
	lmk_str_push(mainC, "\treturn 0;\n");
	lmk_str_push(mainC, "}\n");

	// Now, write this out to the file and then close the file.
	write(file, mainC->raw, mainC->length);

	// Close this file.
	close(file);
}

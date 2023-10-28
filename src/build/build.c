#include <lmc/build.h>
#include <lmc/parser.h>
#include <lmk/system.h>
#include <lmc/optimize.h>

typedef struct {
	/**
	 * @brief The total number of files the compiler needs to emit code for.
	 */
	uint32_t total;

	/**
	 * @brief The number of files the compiler has emitted code for.
	 */
	uint32_t current;
}	LmkBuildTarget;

// This utility function is used to help us print the progress bar.
static void updateProgressBar(LmkBuildTarget* target) {
	const int bars = 50;

	// Push the gray text color modifier...
	printf("\r%s  ", "🏗️");
	if(target->current == 0) {
		printf("\e[37m");
	}

	// Push the green text color modifier...
	else {
		printf("\e[32m");
	}

	// Now... we do the match with our total number of objects.
	int current = target->current * bars / target->total;
	int other = bars - current;

	// Then this is fair enough...
	for(int i = 0; i < current; i++) {
		printf("▇");
	}

	// Now for the rest...
	printf("\e[37m");

	// This is fair enough....
	for(int i = 0; i < other; i++) {
		printf("▇");
	}

	// Print more of this to the screen and increase the amount of progress by 1.
	printf("  %u of %u objects built", target->current++, target->total);
	fflush(stdout); // Flush this to the standard output stream.
}

static void updateOptimizationProgress(int current, int total) {
	printf("\r%s  ", "⚙️");

	// If this is done...
	if(current == total) {
		printf("Optimized %.4u of %.4u objects     \n", current, total);
	}

	// Optimize the others.
	else {
		printf("Optimizing %.4u of %.4u objects", current, total);
		fflush(stdout); // Flush this to the standard output stream.
	}
}

void lmk_compilePackage() {
	LmkString* manFile = lmk_str_init_sized(__compiler->workingDirectory->raw, true, __compiler->workingDirectory->length);
	LmkPackageManifest* manifest = lmk_manifest_parse(manFile);

	// Create the entry file...
	LmkString* entryFile = lmk_str_init_sized(__compiler->workingDirectory->raw, true, __compiler->workingDirectory->length);
	lmk_str_push(entryFile, "/src/main.lmk");

	// After reading this as is..
	__compiler->manifest = manifest; // This is the compilers global manifest file.

	// If this is a private build...
	if(manifest->private) {
		char* tmp = lmk_str_toCString(manifest->prettyName);
		printf("🔒 \e[3mBuilding \"%s\" as a private package.\e[0m\n", tmp);
	}

	if(__compiler->debug) {
		char* version = lmk_str_toCString(manifest->version);
		char* name = lmk_str_toCString(manifest->name);
		printf("🪳 \e[3mBuilding version %s of '%s' in %s debug mode.\e[0m\n",
			version,
			name,
			manifest->native 
			? "native" : "cross-platform");
	}

	else {
		char* version = lmk_str_toCString(manifest->version);
		char* name = lmk_str_toCString(manifest->name);
		printf("🎬 \e[3mBuilding version %s of '%s' in %s debug mode.\e[0m\n",
			version,
			name,
			manifest->native 
			? "native" : "cross-platform");
	}

	// This is it.
	uint64_t start = lmk_getCurrentTimestamp();

	// Next, it is time to build the main file.
	LmkString* mainID = lmk_str_init(null, true);
	lmk_str_pushString(mainID, manifest->name);
	lmk_str_push(mainID, "::main");

	// Let the parser do this.
	LmkParser* parser = lmk_parser_init(lmk_str_cloneString(__compiler->workingDirectory), entryFile, manifest);
	__compiler->parser = parser;

	// Import the standard utility files.
	lmk_parser_parseIncludeFromStd(parser, null, str_clone("std:std"));

	// Parse the main namespace.
	LmkAst* main = lmk_parser_parse(parser, mainID);
	lmk_vec_push(parser->namespaces, main);

	// Next, it is time to optimize all the AST's inside of this project.
	LmkASTOptimizer* optimizer = lmk_opt_init();

	//? Keep iterating onward.
	for(int i = 0; i < parser->namespaces->length; i++) {
		LmkAst* namespace = lmk_vec_itemAt(parser->namespaces, i);

		//* Optimize this and add it to our list of optimized namespaces.
		lmk_vec_push(optimizer->contexts, lmk_opt_optimizeNamespace(optimizer, parser, namespace));

		//* Update the optimization progress.
		updateOptimizationProgress(i + 1, parser->namespaces->length);
	}

	LmkBuildTarget target;
	target.current = 1;

	// Add the symbol table and the tail of the executable.
	target.total = parser->namespaces->length;

	// While this still can go on...
	for(LmkAst* namespace = lmk_vec_next(parser->namespaces);
		is_not_undefined(namespace);
		namespace = lmk_vec_next(parser->namespaces)
	) {
		updateProgressBar(&target);
	}

	// Emit the end result.
	printf("\n");

	// This is fair.
	long double end = (long double)lmk_getCurrentTimestamp();
    printf("✅ \e[32;3mBuilt %s successfully\e[0m (%u LOC in %.3Lf seconds)\n", lmk_str_toCString(manifest->name), __compiler->lines, (end - start)/1000);
}
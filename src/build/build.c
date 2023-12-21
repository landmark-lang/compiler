#include <lmc/build.h>
#include <lmc/parser.h>
#include <lmk/system.h>
#include <lmc/optimize.h>
#include <lmc/emit.h>
#include <lmc/console.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include <sys/stat.h>
#include <fcntl.h>

#include <lmk/fs.h>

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
static inline void updateProgressBar(LmkBuildTarget* target) {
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

	//? If the current amount is equal to the total amount we expect to see...
	if(target->current > target->total) {
		printf("\n"); // Flush this to the standard output stream using the newline character.
	}

	//? Since this is not the last entry...
	else {
		fflush(stdout); // Flush this to the standard output stream.
	}
}

static inline void updateOptimizationProgress(int current, int total) {
	printf("\r%s  ", "⚙️");
	printf("Optimized %u of %u objects            ", current, total);

	if(current == total) {
		printf("\n");
	}

	else {
		fflush(stdout); // Flush this to the standard output stream.
	}
}

static inline int lmk_compiler_makeFile(LmkString* path) {
	// Make this one.
	int file = open(path->raw, O_WRONLY | O_CREAT | O_TRUNC, 0777);

	// If we could not open the symbol table cache, shit on it.
	if(file == -1) {
		printf("❌  \e[31mError (%s): Unable to emit the target code for a namespace '%s'\n\e[0m", errno == EACCES ? "Permission Denied" : "Unknown", path->raw);
		exit(1);
	}

	// Return this one.
	return file;
}

void lmk_compilePackage() {
	LmkString* manFile = lmk_str_init_sized(__compiler->workingDirectory->raw, true, __compiler->workingDirectory->length);
	LmkPackageManifest* manifest = lmk_manifest_parse(manFile);

	// Create the entry file...
	LmkString* entryFile = lmk_str_init_sized(__compiler->workingDirectory->raw, true, __compiler->workingDirectory->length);
	lmk_str_push(entryFile, "/src/main.lmk");

	// After reading this as is..
	__compiler->manifest = manifest; // This is the compilers global manifest file.
	__compiler->targetFiles = lmk_vec_init(TypePointer); // Initialze all the static files.

	LmkString* zigCc = lmk_str_init(lmk_getRoot(null), true);
	lmk_str_push(zigCc, "/util/zig");

	lmk_vec_push(__compiler->targetFiles, zigCc->raw);
	lmk_vec_push(__compiler->targetFiles, "cc");

	//? If this is a debug build...
	if(__compiler->debug) {
		lmk_vec_push(__compiler->targetFiles, "-DNDEBUG");
		lmk_vec_push(__compiler->targetFiles, "-D_GLIBCXX_DEBUG");
	}

	else {
		lmk_vec_push(__compiler->targetFiles, "-O3");
	}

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
	lmk_vec_push(parser->namespaces, lmk_parser_parseIncludeFromStd(parser, null, str_clone("std:std")));

	// Parse the main namespace.
	LmkAst* main = lmk_parser_parse(parser, mainID);
	lmk_vec_push(parser->namespaces, main);

	// Next, it is time to optimize all the AST's inside of this project.
	LmkASTOptimizer* optimizer = lmk_opt_init();
	
	// This optimizer belongs to this parser and vice versa
	optimizer->parser = parser;
	parser->astOptimizer = optimizer;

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

	// Initialize the static bro.
	statics = lmk_str_init("static inline void $___lmk_rt_initStatic() {\n", true);

	// While this still can go on...
	for(LmkAstContext* namespace = lmk_vec_next(optimizer->contexts);
		is_not_undefined(namespace);
		namespace = lmk_vec_next(optimizer->contexts)
	) {
		// Now... emit each namespace in the correct order.
		lmk_emit_namespace(optimizer, namespace);

		// Update the progress bar 
		updateProgressBar(&target);
	}

	// Now, it is time to complete the base namespace.

	//* First, emit the global variables.
	lmk_emit_namespaceGlobals(
		optimizer,
		baseNamespace, (LmkEmissionPair) { 
			.header = std_lmk_base.header,
			.content = std_lmk_base.content,
			.filename = null
		}
	); 

	//* Next, emit the namespace functions.
	lmk_emit_namespaceFunctions(
		optimizer,
		baseNamespace, (LmkEmissionPair) { 
			.header = std_lmk_base.header,
			.content = std_lmk_base.content,
			.filename = null
		}
	);

	//* Create the header files and populate them with content.
	lmk_str_push(std_lmk_base.header, "\n\n#endif //__std_lmk_base\n");
	lmk_makeFile(std_lmk_base_header, std_lmk_base.header);
	lmk_makeFile(std_lmk_base_content, std_lmk_base.content);

	//* First, emit the static initializers
	lmk_emit_staticInitializers(main);

	//* Second, emit the type table information
	lmk_emit_typeTable(main);

	//* Third, emit the onPanic function.
	lmk_emit_onPanicStub(optimizer, main);

	//* Fourth, emit the awaitThread function.
	lmk_emit_awaitThreadStub(optimizer, main);

	//* Next, emit the main function.
	lmk_emit_mainFunction(optimizer, main);

	// Generate the static object and that is the last thing we have to make.
	pid_t assembler = fork();

	// If we failed to spawn the new process.
	if(assembler < 0) {
		__lmkPrintInternalWarning(__compiler->workingDirectory->raw, "Unable to spawn a new process for compiler");
		exit(1);
	}

	//? If this is the child process, we provision this to run zig cc
	if(assembler == 0) {
		LmkString* logPath = lmk_str_init(lmk_getRoot(parser), true);
		lmk_str_push(logPath, "/util/debug.log");

		// Let's craft the runtime incude path.
		LmkString* runtimeInclude = lmk_str_init("-I", true);
		lmk_str_push(runtimeInclude, lmk_getRoot(parser));
		lmk_str_push(runtimeInclude, "/util/lmk_rt");

		// Let's craft the runtime library path.
		LmkString* runtimeLib = lmk_str_cloneString(runtimeInclude);
		lmk_str_replace(runtimeLib, str_clone("-I"), str_clone("-L"));
	
		// Let's craft more of the include path...
		lmk_str_push(runtimeInclude, "/include");

		// Push the compilation target
		lmk_vec_push(__compiler->targetFiles, "-w");
		lmk_vec_push(__compiler->targetFiles, "-o");
		lmk_vec_push(__compiler->targetFiles, __compiler->manifest->name->raw);
		lmk_vec_push(__compiler->targetFiles, "--target=" "x86_64-linux-musl");
		lmk_vec_push(__compiler->targetFiles, lmk_str_toCString(runtimeInclude));
		lmk_vec_push(__compiler->targetFiles, lmk_str_toCString(runtimeLib));
		lmk_vec_push(__compiler->targetFiles, "-lrt_lmk." "x86_64-linux-musl");

		// Start the compilation.
		execv(
			zigCc->raw,
			(char**) __compiler->targetFiles->raw
		);
	}

	else {
		int status;
		waitpid(assembler, &status, 0);

		// Fair enough.
		if(status == 0) {
			// This is fair.
			long double end = (long double)lmk_getCurrentTimestamp();
			printf("✅ \e[32;3mBuilt %s successfully\e[0m (%u LOC in %.3Lf seconds)\n", lmk_str_toCString(manifest->name), __compiler->lines, (end - start)/1000);
		}

		else {
			char buffer[512];
			snprintf(buffer, 512, "If you are seeing this, the assembler has failed with the status '%d'. Please create an issue and attach a screenshot of the message that the assembler has given. If you cannot attach a sceenshot, copy the message. That is fine too.", status);
			__lmkPrintInternalWarning("📢📢📢🚨🚨🚨🪳 Bug Alert", buffer);
		}
	}
}

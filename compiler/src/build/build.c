#include <unistd.h>
#include <stdlib.h>
#include <lmk/lmia.h>
#include <lmc/emit.h>
#include <lmc/build.h>
#include <lmc/lexer.h>
#include <lmk/fs.h>
#include <sys/stat.h>
#include <lmc/parser.h>
#include <lmc/manifest.h>
#include <lmk/alloc_tracker.h>
#include <sys/time.h>
#include <time.h>
#include <errno.h>
#include <fcntl.h>
#include <lmc/version.h>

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

static long long current_timestamp() {
    struct timeval te; 
    gettimeofday(&te, NULL); // get current time
    long long milliseconds = te.tv_sec*1000LL + te.tv_usec/1000; // calculate milliseconds
    return milliseconds;
}

static int msleep(long msec) {
    struct timespec ts;
    int res;

    if (msec < 0) {
        errno = EINVAL;
        return -1;
    }

    ts.tv_sec = msec / 1000;
    ts.tv_nsec = (msec % 1000) * 1000000;

    do {
        res = nanosleep(&ts, &ts);
    } while (res && errno == EINTR);

    return res;
}

static void lmk_compiler_makeDirectory(char* file_path, int mode) {
	char *path = strdup(file_path);
    char  *save_path = path;
    char *sep1;
    char *sep2=0;
    do {
        int idx = (sep2-path)<0 ? 0 : sep2-path;
        sep1 = strchr(path + idx , '/');    
        sep2 = strchr(sep1+1, '/');
        if (sep2) {
            path[sep2-path]=0;
        }
        if(mkdir(path, mode) && errno != EEXIST)
            break;
        if (sep2) {
            path[sep2-path]='/';
        }
    } while (sep2);

    free(save_path);
}

// This utility function is used to help us print the progress bar.
static void updateProgressBar(LmkBuildTarget target) {
	const int bars = 50;

	// Push the gray text color modifier...
	printf("\r%s  ", "🏗️");
	if(target.current == 0) {
		printf("\e[37m");
	}

	// Push the green text color modifier...
	else {
		printf("\e[32m");
	}

	// Now... we do the match with our total number of objects.
	int current = target.current * bars / target.total;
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
	printf("  %u of %u objects built", target.current, target.total);
	fflush(stdout); // Flush this to the standard output stream.
}

static void writeFile(LmkString* target, LmkString* content) {
	// This is the file we open
	int file = open(target->raw, O_WRONLY | O_CREAT | O_TRUNC, 0777);

	// If we could not open the symbol table cache, shit on it.
	if(file == -1) {
		printf("Bail.\n");
		exit(01);
	}

	// Write this into the file.
	write(file, content->raw, content->length);

	// Close the file.
	close(file);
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

	long long start = current_timestamp();

	// Moving forward with life...
	Vec(LmkToken*)* tokens = lmk_lexer_tokenize(entryFile);

	// The working directory of our app.
	LmkString* temp = lmk_str_init_sized(__compiler->workingDirectory->raw, true, __compiler->workingDirectory->length);
	lmk_str_push(temp, "/src");  // First, draft the package root.

	// The directory where the compiler keeps build caches.
	LmkString* cacheDir = lmk_str_init_sized(__compiler->workingDirectory->raw, true, __compiler->workingDirectory->length);
	lmk_str_push(cacheDir, "/cache");

	// The directory where the compiler keeps build projects.
	LmkString* buildDir = lmk_str_init_sized(__compiler->workingDirectory->raw, true, __compiler->workingDirectory->length);
	lmk_str_push(buildDir, "/build");

	// If this is debug mode...
	if(__compiler->debug) {
		lmk_str_push(buildDir, "/debug");
	}

	else {
		lmk_str_push(buildDir, "/release");
	}

	// The ID of the main namespace...
	LmkString* mainID = lmk_str_init_sized(manifest->name->raw, true, manifest->name->length);
	lmk_str_push(mainID, "::main");

	// This is fair enough.
	LmkParser* parser = lmk_parser_init(tokens, lmk_str_toCString(entryFile), lmk_str_toCString(temp), manifest);
	lmk_parser_includeFromStd(parser, str_clone("std://std")); // Include the standard library so that the user does not have to go through the pain of doing so.
	parser->main = null; // Reset this so that the parser does not get any weird ideas...

	// Now... we have built the main AST.
	LmkAst* ast = lmk_parser_parse(parser, mainID);

	// If this is undefined.
	if(is_undefined(ast)) {
		printf("??\n");
		exit(200);
	}

	// Let's count the number of files the compiler has emitted code for.
	LmkBuildTarget package;
	package.current = 1;
	package.total = parser->imports->length + 2; // Add the main namespace and the symbol table.

	// First... let's make the build directory and the cache directory.
	lmk_compiler_makeDirectory(cacheDir->raw, 0777);
	lmk_compiler_makeDirectory(buildDir->raw, 0777);

	// First... make the symbol table cache file.
	LmkString* symbolTableCache = lmk_str_init(null, true);
	lmk_str_pushString(symbolTableCache, cacheDir);
	lmk_str_push(symbolTableCache, "/___symbols.0.lmia");

	// We have built it kind of...?
	LmkString* executableFile = lmk_str_init(null, true);
	lmk_str_pushString(executableFile, buildDir);
	lmk_str_push(executableFile, "/app.lmia");

	// Open the symbol table file for writing.
	LmkString* bytecode = lmk_str_init(null, true);

	// Next, let us instantiate the emitter.
	LmkEmitter* emitter = lmk_emitter_init();
	emitter->target = lmk_str_cloneString(executableFile);

	// First... we push the head section to the bytecode
	lmk_str_pushInt32(bytecode, LMK_LMIA_SIGNATURE);
	lmk_str_pushInt32(bytecode, LMC_VERSION_CODE);
	lmk_str_pushInt16(bytecode, LMK_LMIA_VERSION);

	// Next... we parse the symbolTable using the current emitter and then just spit it out.
	LmkString* symbolTableRaw = lmk_emitter_emitSymbolTable(emitter);

	// Next, write the symbol table cache.
	writeFile(symbolTableCache, symbolTableRaw);
	
	// Append the relevant byte code to the symbol table.
	lmk_str_pushString(bytecode, symbolTableRaw);

	// Now, update the progress bar because we have successfully parsed the symbol table.
	updateProgressBar(package);

	// Next... we emit the imports in order.
	for(LmkAst* namespace = lmk_vec_next(parser->imports); is_not_undefined(namespace); namespace = lmk_vec_next(parser->imports)) {
		if(namespace->type == LmkAstType_Namespace) {
			LmkString* namespaceCode = lmk_emitter_emitNamespace(emitter, namespace);
			lmk_str_pushString(bytecode, namespaceCode);

			// After emitting the namespace... cache it.
			LmkString* cacheFile = lmk_str_init(null, true);
			LmkString* namespaceId = lmk_str_cloneString(namespace->alias);
			lmk_str_replace(namespaceId, str_clone(":"), str_clone("_"));
			lmk_str_pushString(cacheFile, cacheDir);
			lmk_str_push_char(cacheFile, '/');
			lmk_str_pushString(cacheFile, namespaceId);
			lmk_str_push(cacheFile, ".0.lmia");

			// Write it to the file.
			writeFile(cacheFile, namespaceCode);
		}

		else {
			lmk_str_pushString(bytecode, lmk_emitter_emitSyntaxTree(emitter, namespace));
		}

		// Tell the compiler that we have emitted it
		lmk_table_insert(emitter->emitted, namespace->alias, TypeString, (LmkMapValue) {.as_ref = namespace->alias});

		// This is fair enough.
		package.current++;
		updateProgressBar(package);
	}

	// After that...
	LmkString* namespaceCode =  lmk_emitter_emitNamespace(emitter, ast);
	LmkString* cacheFile = lmk_str_init(null, true);
	LmkString* namespaceId = lmk_str_cloneString(ast->alias);
	lmk_str_replace(namespaceId, str_clone(":"), str_clone("_"));
	lmk_str_pushString(cacheFile, cacheDir);
	lmk_str_push_char(cacheFile, '/');
	lmk_str_pushString(cacheFile, namespaceId);
	lmk_str_push(cacheFile, ".0.lmia");

	// Write it to the file.
	writeFile(cacheFile, namespaceCode);
	lmk_str_pushString(bytecode, namespaceCode); // Then... you emit the main namespace.

	package.current++;
	updateProgressBar(package);

	// Finally... emit the tail end of the executable.
	lmk_str_pushString(bytecode, emitter->staticInitialization);

	// Next, we find the main function inside the namespace we have there.
	LmkAst* main = lmk_ast_getChildFrom(ast, str_clone("main(mut std::sys::env::Environment)"));

	// If we could not find the main function.
	if(is_undefined(main)) {
		printf("🔒 \e[3mUnable to find the main function.");
		exit(111);
	}

	// We enter with it.
	lmk_str_push_char(bytecode, OP_enter);
	lmk_str_pushString(bytecode, lmk_emitter_emitSymbolTableIndex(emitter, main));

	// Close the symbol table file.
	writeFile(executableFile, bytecode);

	// Next, write the symbol table cache.
	writeFile(symbolTableCache, symbolTableRaw);

	// After building it, we tell the user it was successful.
	long double end = (long double)current_timestamp();
    printf("\n✅ \e[32;3mBuilt %s successfully\e[0m in %.3Lf seconds\n", lmk_str_toCString(manifest->name), (end - start)/1000);
}
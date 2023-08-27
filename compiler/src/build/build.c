#include <lmc/build.h>
#include <lmc/lexer.h>
#include <lmk/fs.h>
#include <lmc/parser.h>
#include <lmc/manifest.h>
#include <lmk/alloc_tracker.h>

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

	// Moving forward with life...
	Vec(LmkToken*)* tokens = lmk_lexer_tokenize(entryFile);

	// The working directory of our app.
	LmkString* temp = lmk_str_init_sized(__compiler->workingDirectory->raw, true, __compiler->workingDirectory->length);
	lmk_str_push(temp, "/src");  // First, draft the package root.

	// The ID of the main namespace...
	LmkString* mainID = lmk_str_init_sized(manifest->name->raw, true, manifest->name->length);
	lmk_str_push(mainID, "::main");

	// This is fair enough.
	LmkParser* parser = lmk_parser_init(tokens, lmk_str_toCString(entryFile), lmk_str_toCString(temp), manifest);
	lmk_parser_includeFromStd(parser, str_clone("std://std"));
	parser->main = null; // Reset this so that the parser does not get any weird ideas...
	LmkAst* ast = lmk_parser_parse(parser, mainID);

	// After building it, we tell the user it was successful.
    printf("✅ \e[32;3mBuilt %s successfully\e[0m\n", lmk_str_toCString(manifest->name));
}
#include <lmc/build.h>
#include <lmc/lexer.h>
#include <cjson/cJSON.h>
#include <lmk/fs.h>
#include <lmk/console.h>
#include <lmc/parser.h>
#include <lmc/manifest.h>

void lmk_compilePackage(boolean root) {
	// Parse the manifest for the 
	LmkPackageManifest* manifest = lmk_manifest_parse(__compiler->workingDirectory->raw);

	LmkString* entryFile = lmk_str_init(__compiler->workingDirectory->raw, true);
	lmk_str_push(entryFile, "/src/main.lmk");

	LmkVector* tokens = lmk_lexer_tokenize(entryFile->raw);

	// If this is the main package we are building....
	if(root) {
		__compiler->manifest = manifest; // This is the compilers global manifest file.

		// If this is a private build...
		if(manifest->private) {
			printf("🔒 \e[3mBuilding \"%s\" as a private package.\e[0m\n", manifest->prettyName);
		}
	}

	if(__compiler->debug) {
		printf("🪳 \e[3mBuilding version %s of '%s' in %s debug mode.\e[0m\n",
			manifest->version,
			manifest->name,
			manifest->native 
			? "native" : "cross-platform");
	}

	else {
		printf("🎬 \e[3mBuilding version %s of '%s' in %s debug mode.\e[0m\n",
			manifest->version,
			manifest->name,
			manifest->native 
			? "native" : "cross-platform");
	}


	// Next... we take the list of tokens and then... parse them.
	LmkString* temp = lmk_str_init(__compiler->workingDirectory->raw, true);
	lmk_str_push(temp, "/src");  // First, draft the package root.
	LmkString* mainID = lmk_str_init(manifest->name, true);
	lmk_str_push(mainID, "::main");

	// To set up the entryFile for the sake of the parser...
	LmkParser* parser = lmk_parser_init(tokens, str_clone(entryFile->raw), temp->raw, __compiler->manifest);
	LmkAst* main = lmk_parser_parse(parser, mainID->raw);


	// After generating the AST, render it.
	printf("%s\n", lmk_ast_toString(main));


    // You can tell the user we are done now.
    printf("✅ \e[32;3mBuilt %s successfully\e[0m\n", manifest->name);

	// After everything, we cleanup.
	tokens->disposableItems = false; // We do not want to use the default disposal implementation. It won't work.
	LmkToken* current = lmk_vec_next(tokens);

	// While this is not undefined...
	while(is_not_undefined(current)) {		
		if(is_not_undefined(current->value)) {
			free(current->value);
			current->value = undefined;
		}

		if(is_not_undefined(current)) {
			free(current);
			current = undefined;
		}

		// Advance forward once more.
		current = lmk_vec_next(tokens);
	}

	lmk_str_dealloc(temp); // Deallocate this since it is no longer needed.
	lmk_str_dealloc(mainID); // Deallocate this because it is no longer needed.
	lmk_ast_dealloc(main);
	lmk_parser_dealloc(parser);
	lmk_str_dealloc(entryFile); // Deallocate the entry file.
}

void printUnfoundNecessityError(char* value) {
	fprintf(stderr, "⛔  \e[31mCould not find the necessary manifest parameter '%s'. For more information, check the Landmark manifest documentation at https://lmk.nemesysng.com/docs/config_json\n\e[0m", value);
	exit(1);
}

void printInvalidManifestField(char* value, char* entry) {
	fprintf(stderr, "❌  \e[31mCould not parse '%s' because '%s' was missing or invalid.\n\e[0m", value, entry);
	exit(1);
}

void printManifestParseError(char* error) {
	fprintf(stderr, "❌  \e[31mCould not parse 'config.json' file\nError: %s\n\e[0m", error);
	exit(1);
}

void printIncorrectTypeError(char* field, char* expected) {
	fprintf(stderr, "🚫  \e[31mIncorrect type for the '%s' field in the configuration manifest. Expected a '%s'.\n For more information, check the Landmark manifest documentation at https://lmk.nemesysng.com/docs/config_json\e[0m", field, expected);
	exit(1);
}

LmkPackageManifest *lmk_manifest_parse(char *root) {
	// Create the path to this string first...
	LmkString* path = lmk_str_init(root, true);
	lmk_str_push(path, "/config.json");

	// Now then, we need to do something about content.
	char* contents = readTextFile(path->raw);

	// If we could not get the contents...
	if(is_undefined(contents)) {
		fprintf(stderr, "😥\e[31m  Could not find a valid 'config.json' manifest file inside the project's root directory.\n");
		exit(1);
	}

	// The raw manifest.
	cJSON* rawManifest = cJSON_Parse(contents); // Parse the manifest.

	if (rawManifest == NULL) {
        const char *error_ptr = cJSON_GetErrorPtr();
        if (error_ptr != NULL) {
            printManifestParseError((char*)error_ptr);
        }
    }

	LmkPackageManifest* manifest = calloc(1, sizeof(LmkPackageManifest));

	// The name of the package
	cJSON* name = cJSON_GetObjectItemCaseSensitive(rawManifest, "name");

	if (is_not_undefined(name) && cJSON_IsString(name) && (name->valuestring != NULL)) {
		manifest->name = str_clone(name->valuestring);
	}

	else {
		printUnfoundNecessityError("name");
	}

	// The marketable name of the package....
	cJSON* prettyName = cJSON_GetObjectItemCaseSensitive(rawManifest, "prettyName");

	if (is_not_undefined(prettyName) && cJSON_IsString(prettyName) && (prettyName->valuestring != NULL)) {
		manifest->prettyName = str_clone(prettyName->valuestring);
	}

	else {
		printUnfoundNecessityError("prettyName");
	}

	// The... version of the package
	cJSON* version = cJSON_GetObjectItemCaseSensitive(rawManifest, "version");

	if (is_not_undefined(version) && cJSON_IsString(version) && (version->valuestring != NULL)) {
		manifest->version = str_clone(version->valuestring);
	}

	else {
		printUnfoundNecessityError("version");
	}

	// The version code of the package
	cJSON* versionCode = cJSON_GetObjectItemCaseSensitive(rawManifest, "versionCode");

	if (is_not_undefined(versionCode) && cJSON_IsNumber(versionCode) && (versionCode->valueint > 0)) {
		manifest->versionCode = versionCode->valueint;
	}

	else {
		printUnfoundNecessityError("versionCode");
	}

	// The entry point of the package
	cJSON* buildType = cJSON_GetObjectItemCaseSensitive(rawManifest, "type");

	if (is_not_undefined(buildType) && cJSON_IsString(buildType) && (buildType->valuestring != NULL)) {
		if(strcmp(buildType->valuestring, "app") == 0) {
			manifest->buildType = App;
		}

		else if(strcmp(buildType->valuestring, "lib") == 0) {
			manifest->buildType = Library;
		}

		else if(strcmp(buildType->valuestring, "plugin") == 0) {
			manifest->buildType = Plugin;
		}

		else {
			manifest->buildType = Unknown;
		}
	}

	else {
		printUnfoundNecessityError("type");
	}

	// The development dependencies of this package
	cJSON* devDependencies = cJSON_GetObjectItemCaseSensitive(rawManifest, "dev");

	if (is_not_undefined(devDependencies) && cJSON_IsObject(devDependencies)) {
		cJSON* next = devDependencies->child;
		manifest->devDependencies = lmk_vec_init(Pointer);
		manifest->devDependencies->disposableItems = true;
		manifest->devDependencies->mutable = true;

		while(is_not_undefined(next)) {
			LmkPackageDependency* dependency = malloc(sizeof(LmkPackageDependency));
			dependency->name = str_clone(next->string);
			dependency->version = null;
			dependency->dist = undefined;
			dependency->versionCode = 0;

			cJSON* depVersion = cJSON_GetObjectItemCaseSensitive(next, "versionCode");
			cJSON* depVersionStr = cJSON_GetObjectItemCaseSensitive(next, "version");
			cJSON* depDistro = cJSON_GetObjectItemCaseSensitive(next, "dist");

			if(is_not_undefined(depVersion) && cJSON_IsNumber(depVersion)) {
				dependency->versionCode = depVersion->valueint;
			}

			else {
				printInvalidManifestField("dev", "versionCode");
			}

			if(is_not_undefined(depVersionStr) && cJSON_IsString(depVersionStr)) {
				dependency->version = str_clone(depVersionStr->valuestring);
			}

			if(is_not_undefined(depDistro) && cJSON_IsString(depDistro)) {
				dependency->dist = str_clone(depDistro->valuestring);				
			}

			if(is_undefined(dependency->dist)) {
				dependency->dist = str_clone("full");
				printf("⚠️  \e[33;3mCould not find a distribution for a given dependency. Defaulting to 'full'.\e[0m\n");
			}
 
			lmk_vec_push(manifest->devDependencies, dependency);
			next = next->next;
		}
	}

	else {
		printUnfoundNecessityError("dev");
	}

	// The dependencies of this package
	cJSON* dependencies = cJSON_GetObjectItemCaseSensitive(rawManifest, "dependencies");

	if (is_not_undefined(dependencies) && cJSON_IsObject(dependencies)) {
		cJSON* next = dependencies->child;
		manifest->dependencies = lmk_vec_init(Pointer);
		manifest->dependencies->disposableItems = true;
		manifest->dependencies->mutable = true;

		while(is_not_undefined(next)) {
			LmkPackageDependency* dependency = malloc(sizeof(LmkPackageDependency));
			dependency->name = str_clone(next->string);
			dependency->version = null;
			dependency->dist = undefined;
			dependency->versionCode = 0;

			cJSON* depVersion = cJSON_GetObjectItemCaseSensitive(next, "versionCode");
			cJSON* depVersionStr = cJSON_GetObjectItemCaseSensitive(next, "version");
			cJSON* depDistro = cJSON_GetObjectItemCaseSensitive(next, "dist");

			if(is_not_undefined(depVersion) && cJSON_IsNumber(depVersion)) {
				dependency->versionCode = depVersion->valueint;
			}

			else {
				printInvalidManifestField("dependencies", "versionCode");
			}

			if(is_not_undefined(depVersionStr) && cJSON_IsString(depVersionStr)) {
				dependency->version = str_clone(depVersionStr->valuestring);
			}

			if(is_not_undefined(depDistro) && cJSON_IsString(depDistro)) {
				dependency->dist = str_clone(depDistro->valuestring);				
			}

			if(is_undefined(dependency->dist)) {
				dependency->dist = str_clone("full");
				printf("⚠️  \e[33;3mCould not find a distribution for a given dependency. Defaulting to 'full'.\e[0m\n");
			}
 
			lmk_vec_push(manifest->dependencies, dependency);
			next = next->next;
		}
	}

	else {
		printUnfoundNecessityError("dependencies");
	}

	// The dependencies of this package
	cJSON* distros = cJSON_GetObjectItemCaseSensitive(rawManifest, "dist");

	if (is_not_undefined(distros) && cJSON_IsObject(distros)) {
		cJSON* next = distros->child;
		manifest->dist = lmk_vec_init(Pointer);
		manifest->dist->disposableItems = true;
		manifest->dist->mutable = true;

		// Used to know if there is any full distribution
		boolean foundFull = false;

		while(is_not_undefined(next)) {
			LmkPackageDistro* distro = malloc(sizeof(LmkPackageDistro));
			distro->name = str_clone(next->string);
			if(str_equals("full", next->string)) {
				foundFull = true;
			}
			distro->includes = lmk_vec_init(Pointer);
			distro->excludes = lmk_vec_init(Pointer);

			cJSON* includes = cJSON_GetObjectItemCaseSensitive(next, "include");
			cJSON* excludes = cJSON_GetObjectItemCaseSensitive(next, "exclude");

			if(is_not_undefined(includes) && cJSON_IsArray(includes)) {
				distro->includes->mutable = true;
				distro->includes->disposableItems = true;
				cJSON* include = null;

				cJSON_ArrayForEach(include, includes) {
					// If this is valid....
					if(cJSON_IsString(include) && is_not_undefined(include->valuestring)) {
						lmk_vec_push(distro->includes, str_clone(include->valuestring));
					}

					else {
						printInvalidManifestField("dist", "include");
					}
				}

				// It is no longer mutable.
				distro->includes->mutable = false;
			}

			if(is_not_undefined(excludes) && cJSON_IsArray(excludes)) {
				distro->excludes->mutable = true;
				distro->excludes->disposableItems = true;
				cJSON* exclusion = null;

				cJSON_ArrayForEach(exclusion, excludes) {
					// If this is valid....
					if(cJSON_IsString(exclusion) && is_not_undefined(exclusion->valuestring)) {
						lmk_vec_push(distro->excludes, str_clone(exclusion->valuestring));
					}

					else {
						printInvalidManifestField("dist", "exclude");
					}
				}

				// It is no longer mutable.
				distro->excludes->mutable = false;
			}

			else {
				printInvalidManifestField("dist", "exclude");
			}
 
			lmk_vec_push(manifest->dist, distro);
			next = next->next;
		}

		// If we didn't find the full distro...
		if(!foundFull) {
			__lmkPrintError(path->raw, "Could not find required distribution 'full' in manifest.", 0, 0, true);
		}
	}

	else {
		printUnfoundNecessityError("dist");
	}

	// The author of the package
	cJSON* author = cJSON_GetObjectItemCaseSensitive(rawManifest, "author");

	if (is_not_undefined(author) && cJSON_IsString(author) && (author->valuestring != NULL)) {
		manifest->author = str_clone(author->valuestring);
	}

	else {
		printUnfoundNecessityError("author");
	}



	// Now it is time to parse those which are truly optional.
	cJSON* native = cJSON_GetObjectItemCaseSensitive(rawManifest, "native");

	if(is_not_undefined(native)) {
		if(!cJSON_IsBool(native)) {
			printIncorrectTypeError("native", "boolean literal");
		}

		manifest->native = native->type == cJSON_True;
		if(manifest->native) {
			printf("⚠️  \e[33;3mNative compilation is unsupported by this version of the Landmark compiler. This would be ignored.\e[0m\n");
		}
	}

	// Is this repository package to its creators?
	cJSON* private = cJSON_GetObjectItemCaseSensitive(rawManifest, "private");

	if(is_not_undefined(private)) {
		if(!cJSON_IsBool(private)) {
			printIncorrectTypeError("private", "boolean literal");
		}

		manifest->private = private->type == cJSON_True;
	}

	// Is this repository private to its users?
	cJSON* encrypted = cJSON_GetObjectItemCaseSensitive(rawManifest, "encrypted");

	if(is_not_undefined(encrypted)) {		
		if(!cJSON_IsBool(encrypted)) {
			printIncorrectTypeError("encrypted", "boolean literal");
		}

		manifest->encrypted = encrypted->type == cJSON_True;
		if(manifest->encrypted) {
			printf("⚠️  \e[33;3mEncrypted compilation is in its testing phase and is not yet supported by the stable version of the compiler. Ignoring.\n\e[0m");
		}
	}


	// The description of the package
	cJSON* description = cJSON_GetObjectItemCaseSensitive(rawManifest, "description");

	if (is_not_undefined(description)) {
		if(!cJSON_IsString(description) || (is_undefined(description->valuestring))) {
			printIncorrectTypeError("description", "string literal that describes the package");
		}

		manifest->description = str_clone(description->valuestring);
	}


	// The repository of the package
	cJSON* repo = cJSON_GetObjectItemCaseSensitive(rawManifest, "repo");

	if (is_not_undefined(repo)) {		
		if(!cJSON_IsString(repo) || (is_undefined(repo->valuestring))) {
			printIncorrectTypeError("repo", "string literal that represents the URL of the package's source repository");
		}

		manifest->repo = str_clone(repo->valuestring);
	}


	// The repository of the package
	cJSON* docs = cJSON_GetObjectItemCaseSensitive(rawManifest, "docs");

	if (is_not_undefined(docs)) {
		if(!cJSON_IsString(docs) || (is_undefined(docs->valuestring))) {
			printIncorrectTypeError("docs", "string literal that represents the URL of the package's documentation");
		}

		manifest->docs = str_clone(docs->valuestring);
	}

	// The licensing information for the package.
	cJSON* license = cJSON_GetObjectItemCaseSensitive(rawManifest, "license");

	if(is_not_undefined(license)) {
		if(!cJSON_IsObject(license)) {
			printIncorrectTypeError("license", "JSON object that describes the license information for this package");
		}

		LmkPackageLicense* licensePtr  = malloc(sizeof(LmkPackageLicense));
		cJSON* file = cJSON_GetObjectItemCaseSensitive(license, "file");
		cJSON* licenseType = cJSON_GetObjectItemCaseSensitive(license, "type");

		// 
		if(is_undefined(file) || !cJSON_IsString(file) || is_undefined(file->valuestring)) {
			printIncorrectTypeError("file", "string literal that represents the relative path to the license file");
		}
	 
		if(is_undefined(licenseType) || !cJSON_IsString(licenseType) || is_undefined(licenseType->valuestring)) {
			printIncorrectTypeError("type", "string literal that represents the name of the license type");
		}

		licensePtr->file = str_clone(file->valuestring);
		licensePtr->name = str_clone(licenseType->valuestring);

		// Bind this value to the manifest license...
		manifest->license = *licensePtr;

		// Free the pointer immediately after.
		free(licensePtr);
	}


	// The compatibility information for the package with different compiler versions
	cJSON* compiler = cJSON_GetObjectItemCaseSensitive(rawManifest, "lmk");

	if(is_not_undefined(compiler)) {
		if(!cJSON_IsObject(compiler)) {
			printIncorrectTypeError("lmk", "JSON object that describes the version information of the compiler that wrote this package");
		}

		LmkCompilerVersion* compilerVersion = malloc(sizeof(LmkCompilerVersion));
		cJSON* minimum = cJSON_GetObjectItemCaseSensitive(compiler, "min");
		cJSON* maximum = cJSON_GetObjectItemCaseSensitive(compiler, "max");

		// 
		if(is_undefined(minimum) || !cJSON_IsNumber(minimum) || minimum->valueint < 1) {
			printIncorrectTypeError("min", "number denoting the minimum version of the Landmark compiler required to compile this package");
		}
	 
		if(is_undefined(maximum) || !cJSON_IsNumber(maximum) || maximum->valueint < 1) {
			printIncorrectTypeError("max", "number denoting the maximum version of the Landmark compiler that can compile this package");
		}

		compilerVersion->min = minimum->valueint;
		compilerVersion->max = maximum->valueint;

		// Bind this value to the manifest license...
		manifest->lmk = *compilerVersion;

		// Free the pointer immediately after.
		free(compilerVersion);
	}

	// Deallocate this
	cJSON_Delete(rawManifest);
	free(contents);
	lmk_str_dealloc(path); // Deallocate the path because we do not need it.
	return manifest;
}

void lmk_manifest_dealloc(LmkPackageManifest* this) {
	if(is_not_undefined(this->author)) {
		free(this->author);
		this->author = undefined;
	}

	if(is_not_undefined(this->dependencies)) {
		// The items are not disposable.
		this->dependencies->disposableItems = false;
		
		// Dispose these one by one.
		LmkPackageDependency* dependency = lmk_vec_next(this->dependencies);

		// While there is still a dependency to delete.
		while(is_not_undefined(dependency)) {
			if(is_not_undefined(dependency->dist))
				free(dependency->dist);
			if(is_not_undefined(dependency->name))
				free(dependency->name);
			if(is_not_undefined(dependency->version))
				free(dependency->version);
			free(dependency);

			// This is now undefined.
			dependency = undefined;

			// Move forward.
			dependency = lmk_vec_next(this->dependencies);
		}

		lmk_vec_dealloc(this->dependencies);
		this->dependencies = undefined;
	}

	if(is_not_undefined(this->devDependencies)) {
		// The items are not disposable.
		this->devDependencies->disposableItems = false;
		
		// Dispose these one by one.
		LmkPackageDependency* dependency = lmk_vec_next(this->devDependencies);

		// While there is still a dependency to delete.
		while(is_not_undefined(dependency)) {
			if(is_not_undefined(dependency->dist))
				free(dependency->dist);
			if(is_not_undefined(dependency->name))
				free(dependency->name);
			if(is_not_undefined(dependency->version))
				free(dependency->version);
			free(dependency);
			// Make this undefined.
			dependency = undefined;

			// Move forward.
			dependency = lmk_vec_next(this->devDependencies);
		}

		lmk_vec_dealloc(this->devDependencies);
		this->devDependencies = undefined;
	}

	if(is_not_undefined(this->description)) {
		free(this->description);
		this->description = undefined;
	}

	if(is_not_undefined(this->dist)) {
		this->dist->disposableItems = false;
		
		// Dispose these one by one.
		LmkPackageDistro* distro = lmk_vec_next(this->dist);

		// While there is still a dependency to delete.
		while(is_not_undefined(distro)) {
			lmk_vec_dealloc(distro->excludes);
			free(distro->name);
			lmk_vec_dealloc(distro->includes);
			free(distro);
	
			distro = undefined;
			// Move forward.
			distro = lmk_vec_next(this->dist);
		}

		// Deallocate the distros
		lmk_vec_dealloc(this->dist);
		distro = undefined;
	}

	if(is_not_undefined(this->docs)) {
		free(this->docs);
		this->docs = undefined;
	}

	if(is_not_undefined(this->entry)) {
		free(this->entry);
		this->entry = undefined;
	}

	if(is_not_undefined(this->license.file)) {
		free(this->license.file);
		this->license.file = undefined;
	}

	if(is_not_undefined(this->license.name)) {
		free(this->license.name);
		this->license.name = undefined;
	}

	if(is_not_undefined(this->name)) {
		free(this->name);
		this->name = undefined;
	}

	if(is_not_undefined(this->prettyName)) {
		free(this->prettyName);
		this->prettyName = undefined;
	}

	if(is_not_undefined(this->repo)) {
		free(this->repo);
		this->repo = undefined;
	}

	if(is_not_undefined(this->version)) {
		free(this->version);
		this->version = undefined;
	}

	// Now, this is undefined.
	free(this);
	this = undefined;
}

LmkPackageDependency* lmk_manifest_getDependency(LmkPackageManifest* this, char* name) {
	LmkPackageDependency* dependency = lmk_vec_next(this->dependencies);

	// Iterate on each dependency until you find the right one...
	while(is_not_undefined(dependency)) {
		if(str_equals(dependency->name, name)) { // Is she the one?
			return dependency; // She's a keeper.
		}
		
		// Move forward, there's plenty of fish in the sea.
		dependency = lmk_vec_next(this->dependencies);
	}

	// Yeah, we didn't find shaiyt.
	return null;
}
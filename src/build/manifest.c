#include <lmc/manifest.h>
#include <cjson/cJSON.h>
#include <lmc/console.h>
#include <lmk/fs.h>
#include <lmk/alloc_tracker.h>

void printUnfoundNecessityError(char* value) {
	fprintf(stderr, "🚫  \e[31mCould not find the necessary manifest parameter '%s'. For more information, check the Landmark manifest documentation at https://lmk.thenemesys.com/docs/config_json\n\e[0m", value);
	exit(1);
}

void printInvalidManifestField(char* value, char* entry) {
	fprintf(stderr, "🚫  \e[31mCould not parse '%s' because '%s' was missing or invalid.\n\e[0m", value, entry);
	exit(1);
}

void printManifestParseError(char* error) {
	fprintf(stderr, "🚫  \e[31mCould not parse 'config.json' file\nError: %s\n\e[0m", error);
	exit(1);
}

void printIncorrectTypeError(char* field, char* expected) {
	fprintf(stderr, "🚫  \e[31mIncorrect type for the '%s' field in the configuration manifest. Expected a '%s'.\n For more information, check the Landmark manifest documentation at https://lmk.thenemesys.com/docs/config_json\e[0m", field, expected);
	exit(1);
}

void printInvalidName(char* name) {
	fprintf(stderr, "🚫  \e[31m The package name '%s' is not valid. A valid Landmark package name can only contain alphanumeric characters, underscores, and dots. For more information, check the Landmark manifest documentation at https://lmk.thenemesys.com/docs/config_json\e[0m\n", name);
	exit(1);
}

static inline boolean isReservedIdentifier(LmkString* value) {
	if(str_equals(value, "tuple")) {
		return true;
	}
	
	// We first check if it is a boolean literal.
	else if(str_equals_any(value, (char*[]){"true", "false"}, 2)) {
		return true;
	}

	// Next, we check if it is a null literal.
	else if(str_equals_any(value, (char*[]){"null", "undefined"}, 2)) {
		return true;
	}

	else if(str_equals(value, "import")) {
		return true;
	}

	else if(str_equals(value, "update")) {
		return true;
	}

	else if(str_equals(value, "to")) {
		return true;
	}

	else if(str_equals(value, "as")) {
		return true;
	}

	else if(str_equals(value, "type")) {
		return true;
	}

	else if(str_equals(value, "is")) {
		return true;
	}

	else if(str_equals(value, "let")) {
		return true;
	}
	
	else if(str_equals(value, "impl")) {
		return true;
	}

	else if(str_equals(value, "from")) {
		return true;
	}

	else if(str_equals(value, "return")) {
		return true;
	}

	else if(str_equals(value, "for")) {
		return true;
	}

	else if(str_equals(value, "foreign")) {
		return true;
	}

	else if(str_equals(value, "comptime")) {
		return true;
	}

	else if(str_equals(value, "binding")) {
		return true;
	}

	else if(str_equals(value, "unsafe")) {
		return true;
	}

	else if(str_equals(value, "enum")) {
		return true;
	}

	else if(str_equals(value, "break")) {
		return true;
	}

	else if(str_equals(value, "continue")) {
		return true;
	}

	else if(str_equals(value, "forever")) {
		return true;
	}

	else if(str_equals(value, "while")) {
		return true;
	}

	else if(str_equals(value, "if")) {
		return true;
	}

	else if(str_equals(value, "else")) {
		return true;
	}

	else if(str_equals(value, "match")) {
		return true;
	}

	else if(str_equals(value, "when")) {
		return true;
	}

	else if(str_equals(value, "block")) {
		return true;
	}

	else if(str_equals(value, "defer")) {
		return true;
	}

	else if(str_equals(value, "async")) {
		return true;
	}

	else if(str_equals(value, "mut")) {
		return true;
	}

	else if(str_equals(value, "final")) {
		return true;
	}

	else if(str_equals(value, "delete")) {
		return true;
	}

	else if(str_equals(value, "lock")) {
		return true;
	}

	else if(str_equals(value, "unlock")) {
		return true;
	}

	else if(str_equals(value, "class")) {
		return true;
	}

	else if(str_equals(value, "fn")) {
		return true;
	}

	else if(str_equals(value, "attr")) {
		return true;
	}

	else if(str_equals(value, "base")) {
		return true;
	}

	else if(str_equals(value, "this")) {
		return true;
	}

	else if(str_equals(value, "Self")) {
		return true;
	}

	else if(str_equals(value, "Base")) {
		return true;
	}

	else if(str_equals_any(value, (char*[]){"__declared", "internal"}, 2)) {
		return true;
	}

	else if(str_equals_any(value, (char*[]){"public", "exclusive" , "classified"}, 3)) {
		return true;
	}

	else if(str_equals_any(value, (char*[]){ "std", "lmk", "lib", "libs", "stdlib"}, 5)) {
		return true;
	}

	else {
		return false;
	}
}

static inline boolean isInvalidName(LmkString* name) {
	if(isReservedIdentifier(name)) {
		return true;
	}

	for(int i = 0; i < name->length; i++) {
		char c = name->raw[i] ;
		if(!isalnum(c) && c != '.' && c != '_') {
			return true;
		}
	}

	return false;
}

LmkPackageManifest* lmk_manifest_parse(LmkString* path) {
	lmk_str_push(path, "/config.json"); // We push this to the top of the working directory.

	// Now then, we need to do something about content.
	LmkString* contents = lmk_readTextFile(path->raw);

	// If we could not get the contents...
	if(is_undefined(contents)) {
		fprintf(stderr, "😥\e[31m  Could not find a valid 'config.json' manifest file inside the project's root directory (%s)\n\e[0m", path->raw);
		exit(1);
	}

	// If we found the manifest file...// The raw manifest.
	cJSON* rawManifest = cJSON_Parse(contents->raw); // Parse the manifest.

	// This is fair game.
	if (rawManifest == NULL) {
        const char *error_ptr = cJSON_GetErrorPtr();
        if (error_ptr != NULL) {
            printManifestParseError((char*)error_ptr);
        }
    }

	// The manifest we return at the end.
	LmkPackageManifest* manifest = lmk_alloc_alloc(__arena, sizeof(LmkPackageManifest));

	// The name of the package
	cJSON* name = cJSON_GetObjectItemCaseSensitive(rawManifest, "name");

	if (is_not_undefined(name) && cJSON_IsString(name) && (name->valuestring != NULL)) {
		manifest->name = lmk_str_init(name->valuestring, false);
	}

	else {
		printUnfoundNecessityError("name");
	}

	// If this is an invalid name, shout!
	if(isInvalidName(manifest->name)) {
		printInvalidName(manifest->name->raw);
	}


	// The marketable name of the package....
	cJSON* prettyName = cJSON_GetObjectItemCaseSensitive(rawManifest, "prettyName");

	if (is_not_undefined(prettyName) && cJSON_IsString(prettyName) && (prettyName->valuestring != NULL)) {
		manifest->prettyName = lmk_str_init(prettyName->valuestring, false);
	}

	else {
		printUnfoundNecessityError("prettyName");
	}



	// The... version of the package
	cJSON* version = cJSON_GetObjectItemCaseSensitive(rawManifest, "version");

	if (is_not_undefined(version) && cJSON_IsString(version) && (version->valuestring != NULL)) {
		manifest->version = lmk_str_init(version->valuestring, false);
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
		manifest->devDependencies = lmk_vec_init(TypePointer);
		manifest->devDependencies->disposableItems = true;
		manifest->devDependencies->mutable = true;

		while(is_not_undefined(next)) {
			LmkPackageDependency* dependency = lmk_alloc_alloc(__arena, sizeof(LmkPackageDependency));
			dependency->name = lmk_str_init(next->string, false);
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
				dependency->version = lmk_str_init(depVersionStr->valuestring, false);
			}

			if(is_not_undefined(depDistro) && cJSON_IsString(depDistro)) {
				dependency->dist = lmk_str_init(depDistro->valuestring, false);				
			}
			
			else {
				dependency->dist = lmk_str_init("full", false);
				printf("⚠️  \e[33;3mCould not find a distribution for a given dependency. Defaulting to 'full'.\e[0m\n");
			}
 
			lmk_vec_push(manifest->devDependencies, dependency);
			next = next->next;
		}
	}

	else {
		printUnfoundNecessityError("dev");
	}


	// Now for the normal dependencies....
	cJSON* dependencies = cJSON_GetObjectItemCaseSensitive(rawManifest, "dependencies");

	if (is_not_undefined(dependencies) && cJSON_IsObject(dependencies)) {
		cJSON* next = dependencies->child;
		manifest->dependencies = lmk_vec_init(TypePointer);
		manifest->dependencies->disposableItems = true;
		manifest->dependencies->mutable = true;

		while(is_not_undefined(next)) {
			LmkPackageDependency* dependency = lmk_alloc_alloc(__arena, sizeof(LmkPackageDependency));
			dependency->name = lmk_str_init(next->string, false);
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
				dependency->version = lmk_str_init(depVersionStr->valuestring, false);
			}

			if(is_not_undefined(depDistro) && cJSON_IsString(depDistro)) {
				dependency->dist = lmk_str_init(depDistro->valuestring, false);				
			}
			
			else  {
				dependency->dist = lmk_str_init("full", false);
				printf("⚠️  \e[33;3mCould not find a distribution for a given dependency. Defaulting to 'full'.\e[0m\n");
			}
 
			lmk_vec_push(manifest->dependencies, dependency);
			next = next->next;
		}
	}

	else {
		printUnfoundNecessityError("dependencies");
	}


	// The different distributions of this package
	cJSON* distros = cJSON_GetObjectItemCaseSensitive(rawManifest, "dist");

	if (is_not_undefined(distros) && cJSON_IsObject(distros)) {
		cJSON* next = distros->child;
		manifest->dist = lmk_vec_init(TypePointer);
		manifest->dist->disposableItems = true;
		manifest->dist->mutable = true;

		// Used to know if there is any full distribution
		boolean foundFull = false;

		while(is_not_undefined(next)) {
			LmkPackageDistro* distro = lmk_alloc_alloc(__arena, sizeof(LmkPackageDistro));
			distro->name = lmk_str_init(next->string, false);
			if(str_equals(distro->name, "full")) {
				foundFull = true;
			}
			distro->includes = lmk_vec_init(TypePointer);
			distro->excludes = lmk_vec_init(TypePointer);

			cJSON* includes = cJSON_GetObjectItemCaseSensitive(next, "include");
			cJSON* excludes = cJSON_GetObjectItemCaseSensitive(next, "exclude");

			if(is_not_undefined(includes) && cJSON_IsArray(includes)) {
				distro->includes->mutable = true;
				distro->includes->disposableItems = true;
				cJSON* include = null;

				cJSON_ArrayForEach(include, includes) {
					// If this is valid....
					if(cJSON_IsString(include) && is_not_undefined(include->valuestring)) {
						lmk_vec_push(distro->includes, lmk_str_init(include->valuestring, false));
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
						lmk_vec_push(distro->excludes, lmk_str_init(exclusion->valuestring, false));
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
			__lmkPrintError(path, "Could not find required distribution 'full' in manifest.", 0, 0, true);
		}
	}

	else {
		printUnfoundNecessityError("dist");
	}



	// The author of the package
	cJSON* author = cJSON_GetObjectItemCaseSensitive(rawManifest, "author");

	if (is_not_undefined(author) && cJSON_IsString(author) && (author->valuestring != NULL)) {
		manifest->author = lmk_str_init(author->valuestring, false);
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
		if(!manifest->native) {
			printf("⚠️  \e[33;3mCross-platform compilation is unsupported by this version of the Landmark compiler. This would be ignored.\e[0m\n");
		}
	}



	// Is this package only accessible  its creators?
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

		manifest->description = lmk_str_init(description->valuestring, false);
	}



	// The repository of the package
	cJSON* repo = cJSON_GetObjectItemCaseSensitive(rawManifest, "repo");

	if (is_not_undefined(repo)) {		
		if(!cJSON_IsString(repo) || (is_undefined(repo->valuestring))) {
			printIncorrectTypeError("repo", "string literal that represents the URL of the package's source repository");
		}

		manifest->repo = lmk_str_init(repo->valuestring, false);
	}



	// The repository of the package
	cJSON* docs = cJSON_GetObjectItemCaseSensitive(rawManifest, "docs");

	if (is_not_undefined(docs)) {
		if(!cJSON_IsString(docs) || (is_undefined(docs->valuestring))) {
			printIncorrectTypeError("docs", "string literal that represents the URL of the package's documentation");
		}

		manifest->docs = lmk_str_init(docs->valuestring, false);
	}



	// The licensing information for the package.
	cJSON* license = cJSON_GetObjectItemCaseSensitive(rawManifest, "license");

	if(is_not_undefined(license)) {
		if(!cJSON_IsObject(license)) {
			printIncorrectTypeError("license", "JSON object that describes the license information for this package");
		}

		LmkPackageLicense* licensePtr  = lmk_alloc_alloc(__arena, sizeof(LmkPackageLicense));
		cJSON* file = cJSON_GetObjectItemCaseSensitive(license, "file");
		cJSON* licenseType = cJSON_GetObjectItemCaseSensitive(license, "type");

		// 
		if(is_undefined(file) || !cJSON_IsString(file) || is_undefined(file->valuestring)) {
			printIncorrectTypeError("file", "string literal that represents the relative path to the license file");
		}
	 
		if(is_undefined(licenseType) || !cJSON_IsString(licenseType) || is_undefined(licenseType->valuestring)) {
			printIncorrectTypeError("type", "string literal that represents the name of the license type");
		}

		licensePtr->file = lmk_str_init(file->valuestring, false);
		licensePtr->name = lmk_str_init(licenseType->valuestring, false);

		// Bind this value to the manifest license...
		manifest->license = *licensePtr;
	}


	// The compatibility information for the package with different compiler versions
	cJSON* compiler = cJSON_GetObjectItemCaseSensitive(rawManifest, "lmk");

	if(is_not_undefined(compiler)) {
		if(!cJSON_IsObject(compiler)) {
			printIncorrectTypeError("lmk", "JSON object that describes the version information of the compiler that wrote this package");
		}

		LmkCompilerVersion* compilerVersion = lmk_alloc_alloc(__arena, sizeof(LmkCompilerVersion));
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
	}

	// As far as end sequences go
	cJSON_Delete(rawManifest);
	return manifest;
}

LmkPackageDependency* lmk_manifest_getDependency(LmkPackageManifest* this, LmkString* name) {
	LmkPackageDependency* dependency = lmk_vec_next(this->dependencies);

	// Iterate on each dependency until you find the right one...
	while(is_not_undefined(dependency)) {
		if(lmk_str_equals(dependency->name, name)) { // Is she the one?
			this->dependencies->cursor = 0;
			return dependency; // She's a keeper.
		}
		
		// Move forward, there's plenty of fish in the sea.
		dependency = lmk_vec_next(this->dependencies);
	}

	// Yeah, we didn't find shaiyt.
	this->dependencies->cursor = 0;
	return null;
}
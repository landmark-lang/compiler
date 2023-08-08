#include <lmc/build.h>
#include <cjson/cJSON.h>
#include <lmk/fs.h>

void lmk_compilePackage() {
	LmkPackageManifest* manifest = lmk_manifest_parse(__compiler->workingDirectory->raw);

	// After everything, deallocate the manifest.
	lmk_manifest_dealloc(manifest);
}

void printNOFoundError(char* value) {
	printf("❌  \e[31mCould not compile. The mandatory manifest entry '%s' was not found.\n", value);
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
		printf("😥 Could not find a valid 'config.json' manifest file inside the project's root directory.");
		exit(1);
	}

	// The raw manifest.
	cJSON* rawManifest = cJSON_Parse(contents); // Parse the manifest.

	if (rawManifest == NULL) {
        const char *error_ptr = cJSON_GetErrorPtr();
        if (error_ptr != NULL) {
            fprintf(stderr, "Error before: %s\n", error_ptr);
        }
    }

	LmkPackageManifest* manifest = calloc(1, sizeof(LmkPackageManifest));

	// The name of the package
	cJSON* name = cJSON_GetObjectItemCaseSensitive(rawManifest, "name");

	if (!is_undefined(name) && cJSON_IsString(name) && (name->valuestring != NULL)) {
		manifest->name = str_clone(name->valuestring);
	}

	else {
		printNOFoundError("name");
	}

	// The marketable name of the package....
	cJSON* prettyName = cJSON_GetObjectItemCaseSensitive(rawManifest, "prettyName");

	if (!is_undefined(prettyName) && cJSON_IsString(prettyName) && (prettyName->valuestring != NULL)) {
		manifest->prettyName = str_clone(prettyName->valuestring);
	}

	else {
		printNOFoundError("prettyName");
	}

	// The... version of the package
	cJSON* version = cJSON_GetObjectItemCaseSensitive(rawManifest, "version");

	if (!is_undefined(version) && cJSON_IsString(version) && (version->valuestring != NULL)) {
		manifest->version = str_clone(version->valuestring);
	}

	else {
		printNOFoundError("version");
	}

	// The version code of the package
	cJSON* versionCode = cJSON_GetObjectItemCaseSensitive(rawManifest, "versionCode");

	if (!is_undefined(versionCode) && cJSON_IsNumber(versionCode) && (versionCode->valueint != 0)) {
		manifest->versionCode = versionCode->valueint;
	}

	else {
		printNOFoundError("versionCode");
	}

	// The entry point of the package
	cJSON* buildType = cJSON_GetObjectItemCaseSensitive(rawManifest, "type");

	if (!is_undefined(buildType) && cJSON_IsString(buildType) && (buildType->valuestring != NULL)) {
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
		printNOFoundError("version");
	}

	// The development dependencies of this package
	cJSON*

	/*
	let mut dependencies: Vec<Dependency> = Vec::new();
	let mut dev_dependencies: Vec<Dependency> = Vec::new();
	let mut author: String = String::new();
	let mut dist: Vec<Distro> = Vec::new();
	*/

	// Deallocate this
	cJSON_Delete(rawManifest);
	free(contents);
	lmk_str_dealloc(path); // Deallocate the path because we do not need it.
	return manifest;
}

void lmk_manifest_dealloc(LmkPackageManifest* this) {
	if(!is_undefined(this->author)) {
		free(this->author);
		this->author = undefined;
	}

	if(!is_undefined(this->dependencies)) {
		// The items are not disposable.
		this->dependencies->disposableItems = false;
		
		// Dispose these one by one.
		LmkPackageDependency* dependency = lmk_vec_next(this->dependencies);

		// While there is still a dependency to delete.
		while(!is_undefined(dependency)) {
			free(dependency->dist);
			free(dependency->name);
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

	if(!is_undefined(this->devDependencies)) {
		// The items are not disposable.
		this->devDependencies->disposableItems = false;
		
		// Dispose these one by one.
		LmkPackageDependency* dependency = lmk_vec_next(this->devDependencies);

		// While there is still a dependency to delete.
		while(!is_undefined(dependency)) {
			free(dependency->dist);
			free(dependency->name);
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

	if(!is_undefined(this->description)) {
		free(this->description);
		this->description = undefined;
	}

	if(!is_undefined(this->dist)) {
		this->dist->disposableItems = false;
		
		// Dispose these one by one.
		LmkPackageDistro* distro = lmk_vec_next(this->dist);

		// While there is still a dependency to delete.
		while(!is_undefined(distro)) {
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

	if(!is_undefined(this->docs)) {
		free(this->docs);
		this->docs = undefined;
	}

	if(!is_undefined(this->entry)) {
		free(this->entry);
		this->entry = undefined;
	}

	if(!is_undefined(this->license.file)) {
		free(this->license.file);
		this->license.file = undefined;
	}

	if(!is_undefined(this->license.name)) {
		free(this->license.name);
		this->license.name = undefined;
	}

	if(!is_undefined(this->name)) {
		free(this->name);
		this->name = undefined;
	}

	if(!is_undefined(this->prettyName)) {
		free(this->prettyName);
		this->prettyName = undefined;
	}

	if(!is_undefined(this->repo)) {
		free(this->repo);
		this->repo = undefined;
	}

	if(!is_undefined(this->version)) {
		free(this->version);
		this->version = undefined;
	}

	// Now, this is undefined.
	free(this);
}
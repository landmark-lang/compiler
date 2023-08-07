#include <lmc/build.h>
#include <cjson/cJSON.h>

void lmk_compilePackage() {
}

LmkPackageManifest *lmk_manifest_parse(char *path) {
	LmkPackageManifest* manifest = malloc(sizeof(LmkPackageManifest));
	
	return manifest;
}

void lmk_manifest_dealloc(LmkPackageManifest* this) {
	if(is_undefined(this)) { // Never deallocate any undefined nonentities
		return;
	}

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

	if(!is_undefined(this->pretty_name)) {
		free(this->pretty_name);
		this->pretty_name = undefined;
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
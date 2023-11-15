#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include <sys/types.h>
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <lmk/fs.h>
#include <lmk/types.h>
#include <lmk/string.h>
#include <lmk/alloc_tracker.h>
#include <cwalk.h>

#ifndef PATH_MAX
#define PATH_MAX	(4096)
#endif

extern char *executableFile;

void lmk_makeDirectory(char* file_path, int mode) {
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

		#if defined(WIN32)
		if(mkdir(path) && errno != EEXIST)
            break;
		#else
		if(mkdir(path, mode) && errno != EEXIST)
            break;
		#endif // DEBUG
        if (sep2) {
            path[sep2-path]='/';
        }
    } while (sep2);

    free(save_path);
}

void lmk_makeFile(LmkString* target, LmkString* content) {
	// Clear the error first.
	errno = 0;

	// This is the file we open
	int file = open(target->raw, O_WRONLY | O_CREAT | O_TRUNC, 0777);

	// If we could not open the symbol table cache, shit on it.
	if(file == -1) {
		printf("❌  \e[31mError (%s): Unable to emit the target code for a namespace '%s'\n\e[0m", errno == EACCES ? "Permission Denied" : "Unknown", target->raw);
		exit(1);
	}

	// Write this into the file.
	write(file, content->raw, content->length);

	// Close the file.
	close(file);
}

LmkString *lmk_readTextFile(char *path) {
	LmkSourceFile* __ = lmk_readSourceFile(path);
	
	if(is_undefined(__)) {
		return null;
	}
	
	LmkString* str = __->content;
	lmk_alloc_free(__arena, __);
	// Return the content only.
	return str;
}

LmkSourceFile* lmk_readSourceFile(char* path) {
	// This is fair enough.
	LmkSourceFile* source = lmk_alloc_alloc(__arena, sizeof(LmkSourceFile));
	source->checksum = 0;
	source->content = lmk_str_init(null, true);
	source->lines = 0;

	// open the file in write mode
	FILE *fptr = fopen(path, "rb");

	// This is acceptable.
	if(fptr == NULL) {
		return NULL;
	}

	// This is fair enough
	uint32_t index = 0;

	// Keep reading from the file.
	while(1) {
		char ch = fgetc(fptr);

		// If this is the end of the line...
		if(ch == EOF) {
			break;
		}

		if(ch == '\n') {
			source->lines++;
		}

		// Push this character to the top of the content.
		source->checksum += (ch * index) >> (index % 8); // Add this to where you are looking at.
		lmk_str_push_char(source->content, ch);
	}

	// Now, for cleanup.
	fclose(fptr);

	// Return what we have built.
	return source;
}

LmkString* lmk_getCurrentWorkingDirectory() {
   char* cwd = calloc(PATH_MAX, sizeof(char));

	if(is_not_undefined(getcwd(cwd, PATH_MAX))) {
		size_t len = strlen(cwd);
		LmkString* value = lmk_str_init_sized(cwd, false, len);
		free(cwd);
		return value;
	}

	free(cwd);
	return null;
}

LmkVector* lmk_getDirectoryEntries(char* path) {
	LmkVector* vec = lmk_vec_init(TypePointer);
	vec->mutable = true;
	vec->disposableItems = true;

	DIR *dp;
	struct dirent *ep;
	dp = opendir(path);

	if (dp != NULL) {
		while((ep = readdir(dp))) {
			puts(ep->d_name);
			
		}
		
		(void)closedir(dp);
	}

	else {
		return null;
	}

	return vec;
}

LmkString* lmk_getCanonicalPath(char* path) {
	// Buffer to hold the absolute path.
	char* abs = calloc(PATH_MAX, sizeof(char));

	// Get the absolute path first.	
	LmkString* value = lmk_getCurrentWorkingDirectory();

	if(is_undefined(value)) {
		return null;
	}

	//* If this is the absolute path, retrieve it and shoot it.
	if(cwk_path_get_absolute(value->raw, path, abs, PATH_MAX)) {
		size_t len = strlen(abs);

		// This seems fun
		lmk_alloc_free(__arena, value);

		// Allocate this much memory though.
		value = lmk_str_init_sized(abs, false, len);

		// Free abs.
		free(abs);

		// Just return what we got.
		return value;
	}

	// Clear out what we saved before.
	lmk_alloc_free(__arena, value);
	free(abs);

	// Return null.
	return null;
}

LmkString* lmk_getNormalizedPath(char* path) {
	// Buffer to hold the absolute path.
	char* abs = calloc(PATH_MAX, sizeof(char));

	//* If this is the absolute path, retrieve it and shoot it.
	if(cwk_path_normalize(path, abs, PATH_MAX)) {
		size_t len = strlen(abs);

		// Allocate this much memory though.
		LmkString* value = lmk_str_init_sized(abs, false, len);

		// Free abs.
		free(abs);

		// Just return what we got.
		return value;
	}

	// Clear out what we saved before.
	free(abs);

	// Return null.
	return null;

}

boolean lmk_fileExists(char* path) {
	FILE *fptr = fopen(path, "r");
	boolean value = is_not_undefined(fptr);

	if(value) {
		fclose(fptr);
	}

	return value;
}

boolean lmk_dirExists(char* path) {
	DIR *fptr = opendir(path);
	boolean value = is_not_undefined(fptr);

	if(value) {
		closedir(fptr);
	}

	return value;
}
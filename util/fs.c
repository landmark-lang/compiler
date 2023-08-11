#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include <sys/types.h>
#include <dirent.h>
#include <lmk/fs.h>
#include <lmk/types.h>

#ifndef PATH_MAX
#define PATH_MAX	(4096)
#endif

extern char *executableFile;

char *readTextFile(char *path) {
	// creating a character variable
	char ch;

	// Allocate the string we return
	char *temp = calloc(32 * 1024 * 1024, sizeof(char));
	size_t index = 0;

	// open the file in write mode
	FILE *fptr = fopen(path, "rb");

	if(fptr == NULL) {
		return NULL;
	}

	// keep reading the user input from the terminal
	// till Return (Enter) key is pressed
	while(1) {
		ch = fgetc(fptr);

		if(ch == EOF) {
			index += 1;
			break;
		}

		// Increase the size of index by 1 and add this character therein.
		temp[index++] = ch;
	}

	// Checking this out.
	char *c = malloc(index);
	
	// Copy this to its new location.
	memcpy(c, temp, index);

	// Append the null character
	c[index] = '\0';


	// Now, for cleanup.
	fclose(fptr);
	free(temp);

	// Return the contents.
	return c;
}

char* getCurrentWorkingDirectory() {
   char* cwd = calloc(PATH_MAX, sizeof(char));

   	if(!is_undefined(getcwd(cwd, sizeof(cwd)))) {
    	size_t len = strlen(cwd);
		char* value = malloc((len+1) * sizeof(char));
		memcpy(value, cwd, len);
		value[len] = 0;
		free(cwd);

		return value;
   	}

	free(cwd);
	return null;
}

LmkVector* getDirectoryEntries(char* path) {
	LmkVector* vec = lmk_vec_init(Pointer);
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
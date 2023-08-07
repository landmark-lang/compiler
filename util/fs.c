#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lmk/fs.h>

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
		printf("\e[30mUnable to locate the file %s\n", path);
		exit(1);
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

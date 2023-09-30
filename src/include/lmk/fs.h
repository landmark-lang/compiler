#ifndef LandmarkSDK_CompilerUtil_FileSystem
#define LandmarkSDK_CompilerUtil_FileSystem 1

#include <stdio.h>
#include <dirent.h>
#include <lmk/vector.h>
#include <lmk/string.h>

#define LmkDirectoryEntry_Socket	(1)
#define LmkDirectoryEntry_Pipe		(2)
#define LmkDirectoryEntry_Unknown	(3)
#define LmkDirectoryEntry_File		(4)
#define LmkDirectoryEntry_Directory	(5)
#define LmkDirectoryEntry_Link		(6)
#define LmkDirectoryEntry_Block		(7)
#define LmkDirectoryEntry_Registry	(8)

typedef struct __LMK_DirectoryEntry {
	char* path;
	uint8_t type;
}	LmkDirectoryEntry;

typedef struct __LMK_SourceFile {
	uint32_t checksum;
	uint32_t lines;
	LmkString* content;
} 	LmkSourceFile;

/**
 * @since 0.0.1
 * @brief Reads a text file and then returns the contents of the text file.
 * @param path The path of the file that is to be read.
 * @return char* The contents of the file represented by the path supplied.
 */
LmkString* lmk_readTextFile(char* path);

/**
 * @since 0.0.1
 * @brief This function is used to read through file that you probably want a checksum of while reading through
 * it.
 */
LmkSourceFile* lmk_readSourceFile(char* path);

/**
 * @since 0.0.1
 * @brief Gets the current directory of the running program. Might be the interpreter and it might be the native
 * runtime.
 */
LmkString* lmk_getCurrentWorkingDirectory();

/**
 * @since 0.0.1
 * @brief Retrieves the files and subdirectories present inside of the path specified. This returns a structure 
 * with enough useful information about the directory entry that we can keep at runtime.
 */
Vec(LmkDirectoryEntry*)* lmk_getDirectoryEntries(char* path);

/**
 * @since 0.0.1
 * @brief Canonicalizes the path passed to it therefore removing all the './' and '../' and just getting the absolute
 * path.
 */
LmkString* lmk_getCanonicalPath(char* path);

/**
 * @since 0.0.1
 * @brief Does the file denoted by path exist?
 */
boolean lmk_fileExists(char* path);


/**
 * @since 0.0.1
 * @brief Does the directory denoted by path exist?
 */
boolean lmk_dirExists(char* path);

/**
 * @since 0.0.1
 * @brief This is used to remove all the '../' and './' from a file path to make it more natural.
 */
LmkString* lmk_getNormalizedPath(char* path);

/**
 * @since 0.0.1
 * @brief This is used to create a directory and ALL of its parents/children.
 */
void lmk_makeDirectory(char* file_path, int mode);

/**
 * @since 0.0.1
 * @brief This is used to create a new file with content IF already specified.
 */
void lmk_makeFile(LmkString* target, LmkString* content);
#endif // !LandmarkSDK_CompilerUtil_FileSystem
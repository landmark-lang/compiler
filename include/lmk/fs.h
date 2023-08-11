#ifndef LandmarkSDK_CompilerUtil_FileSystem
#define LandmarkSDK_CompilerUtil_FileSystem 1

#include <lmk/vector.h>

/**
 * @since 0.0.1
 * @brief Reads a text file and then returns the contents of the text file.
 * @param path The path of the file that is to be read.
 * @return char* The contents of the file represented by the path supplied.
 */
char* readTextFile(char* path);

/**
 * @since 0.0.1
 * @brief Get the Current Working Directory object
 * 
 * @return char* 
 */
char* getCurrentWorkingDirectory();

/**
 * @since 0.0.1
 * @brief Get the Directory Entries object
 * 
 * @param path 
 * @return void* 
 */
LmkVector* getDirectoryEntries(char* path);

#endif // !LandmarkSDK_CompilerUtil_FileSystem
#ifndef LandmarkSources_Util_Console
#define LandmarkSources_Util_Console 1

#include <lmk/types.h>
#include <lmk/string.h>


/**
 A single character in our progress bar compiler screen that just makes life honestly easier for us.
*/
#define Lmk_ProgressBarSingle	((char*)"▇")

/**
 * @since 0.0.1
 * @brief This is a helper function used to provide a kind of uniform interface to printing warnings to the user
 * that are typically from the compiler or virtual machine.
 * 
 * @param source The source of your problems.
 * @param error The warning to print.
 * @param line The line in the source file that propagated this warning. 
 * @param column The column in the source file that propagated this warning.
 */
void __lmkPrintWarning(char* source, char* error, size_t line, size_t column);

/**
 * @since 0.0.1
 * @brief This is a helper function used to provide a kind of uniform interface to printing errors to the user
 * that are typically from the compiler or virtual machine. In the case they come from the virtual machine, this
 * is typically unhandled exceptions or security during runtime.
 *
 * @param source The source of your problems.
 * @param error The error to print.
 * @param line The line in the source file that propagated this error. 
 * @param column The column in the source file that propagated this error.
 * @param terminate Should the compiler/interpreter terminate the program as a result of this issue?
 */
void __lmkPrintError(LmkString* source, char* error, size_t line, size_t column, boolean terminate);

/**
 * @since 0.0.1
 * @brief Fanciful function used to just print warning messages that might be helpful to the user. Usually from the
 * context of interpretation or compilation.
 * 
 * @param source The source of the issues. Namely, the problematic context that generated the problem.
 * @param error The warning to print.
 */
void __lmkPrintInternalWarning(char* source, char* error);
#endif
#ifndef LandmarkSDK_Compiler_Build
#define LandmarkSDK_Compiler_Build 1

// Include the Landmark typeset.
#include <lmc/manifest.h>
#include <args.h>


/// No warnings at all.
#define LMK_LEVEL_WARNING_NONE			(0)

/// Warn users only about problems that come from their code.
#define LMK_LEVEL_WARNING_DEFAULT		(1)

/// This is the warning level that would warn about your code and internal issues.
#define LMK_LEVEL_WARNING_INTERNAL		(2)

/// This is the warning level that exists just to make the compiler a bitch.
#define LMK_LEVEL_WARNING_PEDANTIC		(3)

/**
 * @since 0.0.1
 * @brief This is the runtime representation of the compiler and it is used to keep track of the flags or arguments
 * used to startup the compiler and all of its other variables.
 */
typedef struct __LMK_COMPILER_RUNTIME {
	/// @brief Is the compiler running in debug mode?
	boolean debug;

	/// @brief The path the compiler is currently working inside of.
	LmkString* workingDirectory;

	/// @brief The manifest file of the package we are currently compiling.
	LmkPackageManifest* manifest;

	/// @brief the level of warnings that we are allowed to start printing from.
	uint8_t warningLevel;

	/// @brief This is how much optimisation was added as a compiler flag.
	uint8_t optimisationLevel;

	/// @brief The number of threads to use to compile the package.
	uint16_t threads;
}	LmkCompiler;


/**
 * @since 0.0.1
 * @brief This is the compiler that is currently running in real time. Using this as context, we advance and that is
 * it.
 */
extern LmkCompiler* __compiler;

/**
 * @since 0.0.1
 * @brief This is used to compiler the entire package using the arguments and flags that have been passed to the 
 * compiler.
 * 
 * @param root Is this the package that we are building as a whole? When this is false, it means that this is an attempt
 * to build a library on behalf of the main app or library.
 */
void lmk_compilePackage(boolean root);

#endif // !LandmarkSDK_Compiler_Build
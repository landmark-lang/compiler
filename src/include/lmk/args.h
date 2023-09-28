#ifndef LandmarkSDK_Util_Args
#define LandmarkSDK_Util_Args 1

#include <lmk/vector.h>
#include <lmk/string.h>

/**
 * @brief A reference to the arguments that were passed to the command line.
 */
extern LmkVector* __commandLineArgs;

/**
 * @brief The path to the executable we are running.
 */
extern char* __executablePath;

/**
 * @since 0.0.1
 * @brief This is a function used to parse the command line arguments of a program. Typically, the compiler,
 * virtual machine or an app that has been natively compiled.
 *
 * @param argc The number of arguments that were received.
 * @param args The pure string literals we are supposed to parse as arguments.
 * @param internal Are we parsing arguments from the Landmark interpreter or compiler?
 *
 * @return A vector containing the arguments that were parsed and returned from the command line.
 */
LmkVector* parseCommandLineArguments(int argc, char** args, boolean internal);

#endif // !LandmarkSDK_Util_Args
#include <args.h>
#include <lmk/fs.h>
#include <lmc/version.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>

char* __executablePath;
LmkVector* __commandLineArgs;
LmkCompiler* __compiler;
LmkAllocationTracker* __arena;

int main(int argc, char** args) {
    // First, keep the path of this executable in memory.
    __executablePath = args[0];
    __arena = lmk_alloc_init();
    __commandLineArgs = parseCommandLineArguments(argc, args, true);

    // Get the verb...
    LmkString* verb = lmk_vec_next(__commandLineArgs);

    // Deallocate the entire arena.
    lmk_alloc_dealloc(__arena);
    return 0;
}


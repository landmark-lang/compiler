#include <lmk/fs.h>
#include <lmc/version.h>
#include <lmc/build.h>
#include <lmk/alloc_tracker.h>
#include <lmc/console.h>
#include <lmc/help.h>
#include <signal.h>
#include <execinfo.h>

char* __executablePath;
LmkVector* __commandLineArgs;
LmkCompiler* __compiler;
LmkAllocationTracker* __arena;

void lmc_segfault_handler(int ss) {
    void* array[64];
    char** strings;
    int size;

    size = backtrace(array, 64);
    strings = backtrace_symbols(array, 64);

    if(is_not_undefined(strings)) {
        printf("Obtained %d stack frames.\n", size);

        for(int i = 0; i < size; i++) {
            printf("\n%s", strings[i]);
            fflush(stdout);
        }
    }

    // Deallocate this.
    free(strings);
}

int main(int argc, char** args) {
    //signal(SIGSEGV, &lmc_segfault_handler);
    //signal(SIGILL, &lmc_segfault_handler);

    // First, keep the path of this executable in memory.
    __executablePath = args[0];
    __arena = lmk_alloc_init();
    __commandLineArgs = parseCommandLineArguments(argc, args, true);

    // If the number of arguments is not sufficient...
    if(argc < 2) {
        __lmkPrintError(str_clone(args[0]), "Invalid use of the compiler. You are required to pass at least one argument to this executable. For more information, type \"lmc help\" to read our documentation on how to use the Landmark compiler.", 1, 1, true);
    }

    // Get the verb...
    LmkString* verb = lmk_vec_next(__commandLineArgs);

    if(str_equals(verb, "build")) {
        // Now to parse the arguments...
        __compiler = (LmkCompiler*)lmk_alloc_alloc(__arena, sizeof(LmkCompiler));
        __compiler->debug = true;
        __compiler->manifest = null;
        __compiler->optimisationLevel = 0;
        __compiler->threads = 1;
        __compiler->warningLevel = LMK_LEVEL_WARNING_DEFAULT;

        boolean foundWd = false;
        boolean foundOptimisation = false;
        boolean foundWarning = false;

        // The current argument we are considering.
        LmkString* current = lmk_vec_next(__commandLineArgs);

        // While this is still in bounds..
        while(is_not_undefined(current)) {
            if(str_equals(current, "--release")) {
                __compiler->debug = false; // This is a debug build.
            }

            else if(str_equals(current, "--debug")) {
                __compiler->debug = true;
            }

            else if(str_equals(current, "-W0")) {
                if(!foundWarning) {
                    __compiler->warningLevel = LMK_LEVEL_WARNING_NONE;
                    foundWarning = true;
                }
            }

            else if(str_equals(current, "-W1")) {
                if(!foundWarning) {
                    __compiler->warningLevel = LMK_LEVEL_WARNING_DEFAULT;
                    foundWarning = true;
                }
            }

            else if(str_equals(current, "-W2")) {
                if(!foundWarning) {
                    __compiler->warningLevel = LMK_LEVEL_WARNING_INTERNAL;
                    foundWarning = true;
                }
            }

            else if(str_equals(current, "-W3")) {
                if(!foundWarning) {
                    __compiler->warningLevel = LMK_LEVEL_WARNING_PEDANTIC;
                    foundWarning = true;
                }
            }

            else if(str_equals(current, "-O0")) {
                if(!foundOptimisation) {
                    __compiler->optimisationLevel = 0;
                    foundOptimisation = true;
                }
            }
            
            else if(str_equals(current, "-01")) {
                if(!foundOptimisation) {
                    __compiler->optimisationLevel = 1;
                    foundOptimisation = true;
                }
            }
            
            else if(str_equals(current, "-02")) {
                if(!foundOptimisation) {
                    __compiler->optimisationLevel = 2;
                    foundOptimisation = true;
                }
            }

            else if(lmk_str_startsWith(current, lmk_str_init("--nthreads=", false))) {
                // Do nothing for now.
                printf("Skipping thread allocation");
            }

            else if(lmk_str_startsWith(current, lmk_str_init("--path=", false))) {
                // We found the working directory.
                foundWd = true;
                size_t start = lmk_str_firstIndexOf(current, lmk_str_init("=", false));
                __compiler->workingDirectory = lmk_getCanonicalPath(lmk_str_substring(current, start + 1, current->length - start - 1)->raw);
            }

            else {
                printf("Ignoring unknown build argument '%s'\n", current->raw);
            }


            // Advance at the end.
            current = lmk_vec_next(__commandLineArgs);
        }

        // If we still did not find the working directory....
        if(!foundWd) {
            __compiler->workingDirectory = lmk_getCurrentWorkingDirectory();
        }

        // Now, compile the package.
        lmk_compilePackage();
    }

    else if(str_equals(verb, "clean")) {

    }

    else if(str_equals(verb, "create")) {

    }

    else if(str_equals(verb, "install")) {
        
    }

    else if(str_equals(verb, "remove")) {

    }

    else if(str_equals(verb, "publish")) {
        
    }

    else if(str_equals(verb, "login")) {
        
    }

    else if(str_equals(verb, "help")) {
        lmk_printHelp();
    }

    else if(str_equals(verb, "version")) {
        printf("⚙️  Landmark Compiler\n\e[34mBuild Number: %d\n\e[36mVersion: %s\n", LMC_VERSION_CODE, LMC_VERSION);
    }

    else {
        printf("❌  \e[31mUnknown compiler verb '%s'. Please type 'help' if you are having trouble using the compiler.\n", verb->raw);
    }

    // Deallocate the entire arena.
    lmk_alloc_dealloc(__arena);
    return 0;
}


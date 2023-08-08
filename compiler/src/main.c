#include <args.h>
#include <lmk/fs.h>
#include <lmc/version.h>
#include <lmc/build.h>

char* __executablePath;
LmkVector* __commandLineArgs;
LmkCompiler* __compiler;
/* "✅ Built package successfully. %s\n";
"😄 Found build directory.";
"😥 Could not find the project root directory that was specified.";
"😥 Could not find a valid 'config.json' manifest file inside the project's root directory.";
"🪳 Building the package in debug mode '{}' with '{}' as the entry point.";
"🎬 Building the package in release mode '{}' with '{}' as the entry point.";
"❌  Unable to parse manifest: ";
"⚠️  From: '{}'\nOn line #{} and column #{}\nWarning: {} {:?}";
"❌  From: {}\nOn line #{} and column #{}\nError: {}";*/

int main(int argc, char** args) {
    // First, keep the path of this executable in memory.
    __executablePath = args[0];
    __commandLineArgs = parseCommandLineArguments(argc, args, true);

    // Get the verb...
    LmkString* verb = lmk_vec_next(__commandLineArgs);

    // If this is telling the user to build something....
    if(lmk_str_equals(verb, "build")) {
        // We do not need this anymore.
        LmkCompiler* compiler = (LmkCompiler*)malloc(sizeof(LmkCompiler));
        compiler->debug = true;
        compiler->manifest = null;
        compiler->optimisationLevel = 0;
        compiler->threads = 1;
        compiler->warningLevel = LMK_LEVEL_WARNING_DEFAULT;

        boolean foundWd = false;
        boolean foundOptimisation = false;
        boolean foundWarning = false;
        
        LmkString* current = lmk_vec_next(__commandLineArgs);
        while(!is_undefined(current)) {
            if(lmk_str_equals(current, "--release")) {
                compiler->debug = false; // This is a debug build.
            }

            else if(lmk_str_equals(current, "--debug")) {
                compiler->debug = true;
            }

            else if(lmk_str_equals(current, "-W0")) {
                if(!foundWarning) {
                    compiler->warningLevel = LMK_LEVEL_WARNING_NONE;
                    foundWarning = true;
                }
            }

            else if(lmk_str_equals(current, "-W1")) {
                if(!foundWarning) {
                    compiler->warningLevel = LMK_LEVEL_WARNING_DEFAULT;
                    foundWarning = true;
                }
            }

            else if(lmk_str_equals(current, "-W2")) {
                if(!foundWarning) {
                    compiler->warningLevel = LMK_LEVEL_WARNING_INTERNAL;
                    foundWarning = true;
                }
            }

            else if(lmk_str_equals(current, "-W3")) {
                if(!foundWarning) {
                    compiler->warningLevel = LMK_LEVEL_WARNING_PEDANTIC;
                    foundWarning = true;
                }
            }

            else if(lmk_str_equals(current, "-O0")) {
                if(!foundOptimisation) {
                    compiler->optimisationLevel = 0;
                    foundOptimisation = true;
                }
            }
            
            else if(lmk_str_equals(current, "-01")) {
                if(!foundOptimisation) {
                    compiler->optimisationLevel = 1;
                    foundOptimisation = true;
                }
            }
            
            else if(lmk_str_equals(current, "-02")) {
                if(!foundOptimisation) {
                    compiler->optimisationLevel = 2;
                    foundOptimisation = true;
                }
            }

            else if(lmk_str_startsWith(current, "--nthreads=")) {
                // Do nothing for now.
                printf("Skipping thread allocation");
            }

            else if(lmk_str_startsWith(current, "--path=")) {
                // We found the working directory.
                foundWd = true;
                size_t start = lmk_str_firstIndexOf(current, "=");
                char* wd = lmk_str_substring(current, start + 1, current->length - start - 1);
                compiler->workingDirectory = lmk_str_init(wd, false);
                // Clean this out since I don't need it nomore.
                free(wd);
            }

            else {
                printf("Ignoring unknown compiler argument '%s'\n", current->raw);
            }

            current = lmk_vec_next(__commandLineArgs);
        }

        // If you still have not found the working directory.
        if(!foundWd) {
            compiler->workingDirectory = lmk_str_init(".", false);
        }

        // This is our compiler instance
        __compiler = compiler;

        // Compile the entire package
        lmk_compilePackage();
    }

    else if(lmk_str_equals(verb, "clean")) {

    }

    else if(lmk_str_equals(verb, "create")) {

    }

    else if(lmk_str_equals(verb, "install")) {
        
    }

    else if(lmk_str_equals(verb, "remove")) {

    }

    else if(lmk_str_equals(verb, "publish")) {
        
    }

    else if(lmk_str_equals(verb, "login")) {
        
    }

    else if(lmk_str_equals(verb, "help")) {
        // Show help prompt
    }

    else if(lmk_str_equals(verb, "version")) {
        printf("⚙️  Landmark Compiler\n\e[34mBuild Number: %d\n\e[36mVersion: %s\n", LMC_VERSION_CODE, LMC_VERSION) ;
    }

    else {
        printf("❌  \e[31mUnknown compiler verb '%s'. Please type 'help' if you are having trouble using the compiler.\n", verb->raw);
    }



    // After compiling the package, we clean up...
    if(!is_undefined(__compiler->workingDirectory)) {
        lmk_str_dealloc(__compiler->workingDirectory);
    }

    // If the manifest is still allocated.
    if(!is_undefined(__compiler->manifest)) {
        lmk_manifest_dealloc(__compiler->manifest);
    }

    // Free the compiler's memory then.
    free(__compiler); // Deallocate the compiler

    // Clean up the command line arguments.
    __commandLineArgs->disposableItems = true;
	lmk_vec_dealloc(__commandLineArgs);
    return 0;
}


#include <lmk/args.h>

LmkVector* parseCommandLineArguments(int argc, char** args, boolean internal) {
	int start = internal ? 1 : 2;
	LmkVector* vector = lmk_vec_init_sized(TypeString, argc - start);
	vector->mutable = true; // Its temporarily mutable.

	for(int i = start; i < argc; ++i) {
		lmk_vec_push(vector, lmk_str_init(args[i], false));
	}

	// This is no longer mutable.
	vector->mutable = false;
	return vector;
}
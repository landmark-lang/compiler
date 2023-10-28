// Foreground...
// Purple: \e[30m
// Red: \e[31m
// Green: \e[32m
// Yellow: \e[33m
// Blue: \e[34m
// Light Purple: \e[35m
// Aquamarine: \e[36m
// White: \e[37m

// Background...
// Purple: \e[40m
// Red: \e[41m
// Green: \e[42m
// Yellow: \e[43m
// Blue: \e[44m
// Light Purple: \e[45m
// Aquamarine: \e[46m
// White: \e[47m
#include <lmc/console.h>
#include <lmk/alloc_tracker.h>

void __lmkPrintWarning(char *source, char *error, size_t line, size_t column) {
	fprintf(stderr, "⚠️  \e[33mFrom: '%s' on line %ld,%ld\nWarning: %s\n\e[0m", source, line, column, error);
}

void __lmkPrintInternalWarning(char* source, char* error) {
	fprintf(stderr, "⚠️  \e[33,3mReason: %s\n%s\n\e[0m", source, error);
}

void __lmkPrintError(LmkString *source, char *error, size_t line, size_t column, boolean terminate) {
	fprintf(stderr, "\n❌  \e[31mFrom: '%s' on line %ld,%ld\nError: %s\n\e[0m", source->raw, line, column, error);

	if(terminate) {
		if(is_not_undefined(__arena))
			lmk_alloc_dealloc(__arena); // Deallocate this guy before closing to avoid leaving everything to the OS.

		exit(1);
	}
}

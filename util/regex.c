#include <lmk/regex.h>

boolean lmk_regex_match(char* pattern, char* source) {
	int e, ep;
	wregex_t* regex = wrx_comp(pattern, &e, &ep);
	wregmatch_t *matches;

	if(is_undefined(regex)) {
		return failed; // Yeah, this blows out of proportion.
	}

	if(regex->n_subm > 0) {
	    matches = calloc(sizeof *matches, regex->n_subm);
	    if(is_undefined(matches)) {
	        wrx_free(regex);
			return failed;
	    }
	}

	else {
		matches = null;
	}

	// Yeah we do this once....
	e = wrx_exec(regex, source, matches, regex->n_subm);
	free(matches); // Deallocate the list of matches.
	wrx_free(regex);

	// This is only true when this is 1.
	return e == 1;
}
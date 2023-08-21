#ifndef LandmarkInternal_Util_Regex
#define LandmarkInternal_Util_Regex 1

#include <wregex.h>
#include <lmk/types.h>


/**
 * @since 0.0.1
 * @brief This is used to match a regular expression pattern against its source and return true if there is at 
 * least one match found inside the source.
 * 
 * @param pattern The regular expression to work with
 * @param source The source string to look for this thing in
 */
boolean lmk_regex_match(char* pattern, char* source);

#endif
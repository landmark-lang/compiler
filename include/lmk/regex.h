#ifndef LandmarkInternal_Util_Regex
#define LandmarkInternal_Util_Regex 1

#include <wregex.h>
#include <lmk/types.h>


/**
 * @since 0.0.1
 * @brief 
 * 
 * @param pattern 
 * @param source 
 * @return boolean 
 */
boolean lmk_regex_match(char* pattern, char* source);

#endif
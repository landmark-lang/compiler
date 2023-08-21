#ifndef LandmarkSources_Compiler_Lexer
#define LandmarkSources_Compiler_Lexer 1

#include <lmc/token.h>

/**
 * @since 0.0.1
 * @brief This is a function used to initialize a Landmark token which takes its type, column, and line into
 * account.
 *
 * @param type 
 * @return LmkToken* 
 */
LmkToken* lmk_token_init(TokenType type, size_t line, size_t column, LmkString* value);


LmkVector* lmk_lexer_tokenize(LmkString* path);
#endif // !LandmarkSources_Compiler_Lexer
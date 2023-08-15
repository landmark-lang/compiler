#ifndef LandmarkInternal_Compiler_Parser
#define LandmarkInternal_Compiler_Parser

#include <lmk/types.h>
#include <lmc/token.h>
#include <lmc/manifest.h>
#include <lmc/ast.h>

typedef struct __LMK_Parser {
	/// The list of tokens inside of this 
	Vec(LmkToken*)* tokens;

	/// The namespaces that this 
	Vec(LmkAst*) imports;

	/// The absolute path to the file that this parser is currently occupied with.
	char* file;

	/// The root directory of the project this parser is building.
	char* root;

	/// The Landmark manifest associated with the entire namespace importation.
	LmkPackageManifest* manifest;

	/// The currently running import jobs
	Vec(char*) importJobs;
}	LmkParser;

/**
 * @since 0.0.1
 * @brief This is a function used to create a parser from a token vector and the path of the main namespace of the
 * project in question.
 *
 * @param tokens The token vector that make up the main namespace
 * @param entry The relative path of the main namespace for the package to parse in question.
 * @param root The path that denotes the root directory for the entire package this parser is building in question.
 * @param manifest The manifest of the package in that given directory.
 *
 * @return A new parser that should typically be for the root of a package.
 * @note This is designed to build starting from the entry point of any application. It is required that you do not
 * use this to parse individual Landmark scripts or you might experience unintended behaviour.
 */
LmkParser* lmk_parser_init(Vec(LmkToken*)* tokens, char* entry, char* root, LmkPackageManifest* manifest);

/**
 * @since 0.0.1
 * @brief This is a function that is used to parse the token vector inside of a parser into an Abstract Syntax Tree
 * that would always represent a namespace.
 * 
 * @param this The parser to work with
 * @param id The identifier of the namespace
 *
 * @return An AST that denotes the root namespace of the parser.
 */
LmkAst* lmk_parser_parse(LmkParser* this, char* id);

/**
 * @since 0.0.1
 * @brief Deallocates the memory associated with a parser.
 */
void lmk_parser_dealloc(LmkParser* this);


/**
 * @since 0.0.1
 * @brief A function used to eat the topmost token in a parser's stream from a context where a token type is already
 * expected or known. Which  is typically the case I guess.
 */
LmkToken* lmk_parser_eat(LmkParser* this, TokenType expected, const char* errorMessage);


/**
 * @since 0.0.1
 * @brief A function used to read the token in a parser ahead by a fixed number. It is usually meant to be used in a
 * context where we do not know exactly what it is but we have certain logical assumptions or expectations.
 */
LmkToken* lmk_parser_peek(LmkParser* this, size_t ahead);

/**
 * @since 0.0.1
 * @brief A function used to parse composite statements in Landmark source code.
 */
LmkAst* lmk_parser_parseStatement(LmkParser* this, LmkAst* context, boolean standalone);

/**
 * @since 0.0.1
 * @brief Used to eat the trailing semicolon at the tail of a statement.
 */
void lmk_parser_parseEndOfStatement(LmkParser* this);

/**
 * @since 0.0.1
 * @brief This is used to parse binary operations in their necessary order of precedence.
 */
LmkAst* lmk_parser_parseExpression(LmkParser* this, LmkAst* context);
#endif
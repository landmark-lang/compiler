#ifndef LandmarkSDK_Compiler_Parser
#define LandmarkSDK_Compiler_Parser 1

#include <lmc/ast.h>
#include <lmc/token.h>
#include <lmc/lexer.h>
#include <lmc/manifest.h>

typedef struct {
	/**
	 * @brief All the namespaces that the parser has built up.
	 */
	Vec(LmkAst*)* namespaces;

	/**
	 * @brief The token stream which constitutes a given namespace.
	 */
	Vec(LmkToken*)* tokens;

	/**
	 * @brief The main AST.
	 */
	LmkAst* main;

	/**
	 * @brief The path to the file the parser is currently attending to.
	 */
	LmkString* file;

	/**
	 * @brief The root directory of the folder the project the parser is currently building in.
	 */
	LmkString* root;

	/**
	 * @brief The directory where the parser is currently focusing on.
	 */
	LmkString* currentDirectory;

	/**
	 * @brief The manifest of the app the parser is currently building.
	 */
	LmkPackageManifest* manifest;

	/**
	 * @brief The files we are currently importing. We use this to keep track of what goes where.
	 */
	Vec(char*)* importJobs;
}	LmkParser;

LmkParser* lmk_parser_init(LmkString* path, LmkString* file, LmkPackageManifest* manifest);
LmkAst* lmk_parser_parse(LmkParser* this, LmkString* file);
LmkToken* lmk_parser_eat(LmkParser* this, TokenType expected, const char* errorMessage);
LmkToken* lmk_parser_peek(LmkParser* this, size_t ahead);
LmkAst* lmk_parser_getImport(LmkParser* this, LmkString* id);
void lmk_parser_parseEndOfStatement(LmkParser* this);
LmkFunctionId* lmk_parser_parseFunctionId(LmkParser* this, LmkAst* context);
LmkAst* lmk_parser_getClassDeclaration(LmkParser* this, LmkAst* context, LmkString* id);
LmkAst* lmk_parser_parserTypeIdentifier(LmkParser* this, LmkAst* context);
LmkAst* lmk_parser_getFunctionById(LmkParser* this, LmkFunctionId* fnId);

uint32_t lmk_getMatchingOperator(TokenType token_type);
boolean lmk_isModifierForSymbol(LmkToken* token);
boolean lmk_isArithmeticOperator(LmkToken* token);
boolean lmk_isBitwiseOperator(LmkToken* token);
boolean lmk_isLogicalOperator(LmkToken* token);
boolean lmk_isOperator(LmkToken* token);


LmkAst* lmk_parse_statementInNamespace(LmkParser* this, LmkAst* context);
LmkAst* lmk_parser_parseIncludeFromStd(LmkParser* this, LmkAst* context, LmkString* given);

#endif
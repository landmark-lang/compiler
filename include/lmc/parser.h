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

	/**
	 * Tag the ASTOptimizer for this particular one.
	 */
	void* astOptimizer;
}	LmkParser;

typedef struct {
	uint32_t flags;
	uint32_t scope;
}	LmkModifiers;

LmkParser* lmk_parser_init(LmkString* path, LmkString* file, LmkPackageManifest* manifest);
LmkAst* lmk_parser_parse(LmkParser* this, LmkString* file);
LmkToken* lmk_parser_eat(LmkParser* this, TokenType expected, const char* errorMessage);
LmkToken* lmk_parser_peek(LmkParser* this, size_t ahead);
LmkAst* lmk_parser_getImport(LmkParser* this, LmkString* id);
LmkAst* lmk_parser_getSymbol(LmkParser* this, LmkAst* context, LmkString* id);
void lmk_parser_parseEndOfStatement(LmkParser* this);
char* lmk_getRoot(LmkParser* this);
LmkFunctionId* lmk_parser_parseFunctionId(LmkParser* this, LmkAst* context);
LmkAst* lmk_parser_getClassDeclaration(LmkParser* this, LmkAst* context, LmkString* id);
LmkAst* lmk_parser_parseTypeIdentifier(LmkParser* this, LmkAst* context, LmkAst* parent);
LmkAst* lmk_parser_getFunctionById(LmkParser* this, LmkAst* context, LmkFunctionId* fnId);
void lmk_parser_setAliasFromContext(LmkParser* this, LmkAst* context, LmkAst* symbol);
LmkAst* lmk_parser_buildIdentifierFor(LmkParser* this, LmkAst* context, LmkAst* value);
LmkAst* lmk_parser_makeDirectiveStatement(LmkParser* this, LmkAst* context, LmkDirective directive, LmkAst* value, LmkAst* value2);
LmkAst* lmk_parser_parseTupleAsType(LmkParser* this, LmkAst* context, LmkAst* parent);

LmkOp lmk_getMatchingOperator(TokenType token_type);
boolean lmk_isModifierForSymbol(LmkToken* token);
boolean lmk_isAssignmentOperator(LmkToken* token);
boolean lmk_isArithmeticOperator(LmkToken* token);
boolean lmk_isBitwiseOperator(LmkToken* token);
boolean lmk_isLogicalOperator(LmkToken* token);
boolean lmk_isOperator(LmkToken* token);

LmkAst* lmk_parse_statementInNamespace(LmkParser* this, LmkAst* context);
LmkAst* lmk_parser_parseIncludeFromStd(LmkParser* this, LmkAst* context, LmkString* given);

LmkTemplate* lmk_parser_parseTemplateDeclaration(LmkParser* this,  LmkAst* context);
LmkTemplate* lmk_parser_parseTemplateUtilization(LmkParser* this,  LmkAst* context, LmkAst* parent);
LmkAst* lmk_parser_substituteTypeTemplate(LmkParser* this, LmkAst* context, LmkAst* original, LmkTemplate* template);
LmkAst* lmk_parser_getGenericType(LmkParser* this, LmkAst* context,LmkString* id);

LmkAst* lmk_parser_parseAttributeDeclaration(LmkParser* this, LmkAst* context);
Vec(LmkAst*)* lmk_parser_parseAttributeReference(LmkParser* this, LmkAst* context);
LmkAst* lmk_parser_parseAttributeBody(LmkParser* this, LmkAst* context);

LmkAst* lmk_parser_parseBaseDeclaration(LmkParser* this, LmkAst* context);
LmkAst* lmk_parser_parseBaseBody(LmkParser* this, LmkAst* context);
void lmk_parser_parseBaseImplementation(LmkParser* this, LmkAst* context);

LmkAst* lmk_parser_parseEnumDeclaration(LmkParser* this, LmkAst* context);
LmkAst* lmk_parser_parseEnumBody(LmkParser* this, LmkAst* context);

LmkAst* lmk_parser_parseClassDeclaration(LmkParser* this, LmkAst* context);
LmkAst* lmk_parser_parseClassBody(LmkParser* this, LmkAst* context, LmkAst* class);
LmkAst* lmk_parser_parseObjectReference(LmkParser* this, LmkAst* context, LmkAst* parent, LmkAst* lhs);
LmkAst* lmk_parser_parseStaticReference(LmkParser* this, LmkAst* context, LmkAst* parent, LmkAst* lhs);
boolean lmk_parser_classImplements(LmkAst* class, LmkString* alias);
void lmk_parser_addDependencyToClass(LmkParser* this, LmkAst* class, LmkAst* dependency);

LmkAst* lmk_parser_parseFunctionCall(LmkParser* this, LmkAst* context, LmkAst* parent);
LmkAst* lmk_parser_parseFunctionDeclaration(LmkParser* this, LmkAst* context, LmkAst* parent);
LmkAst* lmk_parser_parseFunctionalType(LmkParser* this, LmkAst* context, LmkAst* parent);
LmkAst* lmk_parser_parseStatementInFunction(LmkParser* this, LmkAst* context, LmkAst* parent);
LmkAst* lmk_parser_parseFunctionAsValue(LmkParser* this, LmkAst* context, LmkAst* parent);

LmkAst* lmk_parser_buildExpression(LmkParser* this, LmkAst* context, LmkOp op, LmkAst* lhs, LmkAst* rhs);
LmkAst* lmk_parser_parseExpression(LmkParser* this, LmkAst* context, LmkAst* parent);
LmkAst* lmk_parser_parseExpressionUnit(LmkParser* this, LmkAst* context, LmkAst* parent);
LmkAst* lmk_parser_parseAssignmentOperator(LmkParser* this, LmkAst* context, LmkAst* parent, LmkAst* lhs);
LmkAst* lmk_parser_parseVariableDeclaration(LmkParser* this, LmkAst* context);
LmkAst* lmk_parser_getParentFunction(LmkParser* this, LmkAst* context);
LmkAst* lmk_parser_getParentClass(LmkParser* this, LmkAst* context);
LmkAst* lmk_parser_getParentNamespace(LmkParser* this, LmkAst* context);

boolean lmk_isBoolean(LmkAst* ast);
LmkAst* lmk_parser_parseSubscriptOperator(LmkParser* this, LmkAst* context, LmkAst* parent, LmkAst* lhs);

#endif
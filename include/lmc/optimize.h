#ifndef LandmarkSDK_Compiler_Optimize
#define LandmarkSDK_Compiler_Optimize 1

#include <lmc/parser.h>

/**
 * @since 0.0.1
 * @brief The representation of namespaces, classes, bases, enums, and attribute declarations after the first
 * round of "optimizations" have been carried out. The first round of optimizations is just really binding types
 * to the ASTs and processing everything in a certain kind of accordance.
 */
typedef struct __LMK_AST_CTX {
	/**
	 * @brief The values declared at this scope. If this is a class, this would be the properties of the class.
	 * If this is a namespace, the global variables.
	 */
	Vec(LmkAst*)* values;

	/**
	 * @brief This is the complete list of functions present at this context and scope.
	 */
	Vec(LmkAst*)* functions;

	/**
	 * @brief This is the list of types declared in a given namespace. Classes, bases, attributes, and enums.
	 */
	Vec(LmkAstContext*)* types;

	/**
	 * @brief This is the ACTUAL value of this context as an abstract syntax tree.
	 */
	LmkAst* raw;
}	LmkAstContext;

typedef struct __LMK_AST_OPTIMIZER {
	/**
	 * @since 0.0.1
	 * @brief This is the list of all contexts that were optimized and identified in this application.
	 */
	Vec(LmkAstContext*)* contexts;

	/**
	 * @since 0.0.1
	 * @brief This is where we keep the identifiers of all tuple types and anonymous struct types so we avoid
	 * repeating their declarations.
	 */
	HashTable(LmkString*, LmkString*)* targetNames;
}	LmkASTOptimizer;

/**
 * @since 0.0.1
 * @brief This is used to retrieve the runtime ID of a given context or type. It is helpful to we can encode all
 * the information we want to see there inside the runtime identifier of anything.
 */
LmkString* lmk_opt_getRuntimeId(LmkASTOptimizer* this, LmkAst* ast);

/**
 * @brief This is used to initialize an instance of an optimizer.
 */
LmkASTOptimizer* lmk_opt_init();

LmkAstContext* lmk_context_init();

LmkAstContext* lmk_opt_optimizeAttribute(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
LmkAstContext* lmk_opt_optimizeBase(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
LmkAstContext* lmk_opt_optimizeClass(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
LmkAstContext* lmk_opt_optimizeEnum(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
LmkAstContext* lmk_opt_optimizeNamespace(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
LmkAst* lmk_opt_optimizeFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
LmkAst* lmk_opt_optimizeVariableDeclaration(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);

void lmk_opt_optimizeExpression(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
void lmk_opt_optimizeFunctionCall(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
void lmk_opt_optimizeStaticReference(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
void lmk_opt_optimizeObjectReference(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
void lmk_opt_optimizeTupleLiteral(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);

boolean lmk_isNumberType(LmkAst* ast);
LmkString* lmk_getTypename(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
LmkAst* lmk_getDataType(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
LmkValueType lmk_getValueType(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);
LmkAst* lmk_opt_matchPureFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast, LmkFunctionId* id);
LmkAst* lmk_opt_matchConstructorFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* class, LmkFunctionId* id);
LmkAst* lmk_opt_matchVariadicFunction(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast, LmkFunctionId* id);
void lmk_opt_fixFunctionCall(LmkASTOptimizer* this, LmkParser* parser, LmkAst* ast);

#endif
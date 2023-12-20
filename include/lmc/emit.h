#ifndef LandmarkSources_Compiler_Emitter
#define LandmarkSources_Compiler_Emitter

#pragma once
#include "optimize.h"

typedef struct {
	/**
	 * @brief This is what to put in the corresponding header file.
	 */
	LmkString* header;

	/**
	 * @brief This is what to put in the corresponding C content file.
	 */
	LmkString* content;

	/**
	 * @brief This is the name of the file we are going to be emitting to. To derive the path for the header file,
	 * we append a .h to the end of this value. For the content itself, we append a .c to the end of this value.
	 */
	LmkString* filename;
}	LmkEmissionPair;

typedef struct {
	LmkString* alias;
	int64_t code;
	LmkAst* ast;
}	LmkTypeMetadata;

/**
 * @brief This is the section of the code that is typically where we initialize all static entities
 * including but not limited to global variables.
 */
extern LmkString* statics;
extern LmkEmissionPair std_lmk_base;
extern LmkString* std_lmk_base_header;
extern LmkString* std_lmk_base_content;
extern LmkAstContext* baseNamespace;

LmkEmissionPair lmk_emit_base(LmkASTOptimizer* this, LmkAstContext* base);
LmkEmissionPair lmk_emit_class(LmkASTOptimizer* this, LmkAstContext* class);
LmkEmissionPair lmk_emit_enum(LmkASTOptimizer* this, LmkAstContext* ast);
void lmk_emit_functionBody(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair);
LmkEmissionPair lmk_emit_namespace(LmkASTOptimizer* this, LmkAstContext* namespace);
void lmk_emit_namespaceGlobals(LmkASTOptimizer* this, LmkAstContext* context, LmkEmissionPair pair);
void lmk_emit_namespaceFunctions(LmkASTOptimizer* this, LmkAstContext* context, LmkEmissionPair pair);

/**
 * @since 0.0.1
 * @brief This function is used to emit the target representation of a given data type. It is worth noting that 
 * for tuple, struct, class, base and enum, we emit a C-style stub in the header file to make sure they are declared
 * ahead of whatever time they might be used.
 */
LmkString* lmk_emit_typeIdentifier(LmkAst* ast);
void lmk_emit_expression(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair);
void lmk_emit_expressionUnit(LmkASTOptimizer* this, LmkAst* ast, LmkEmissionPair pair);
LmkString* lmk_emit_getIdentifier(LmkAst* ast);
LmkString* lmk_emit_addressOf(void* ast);

void lmk_emit_functionalType(LmkASTOptimizer* this, LmkEmissionPair pair, LmkAst* ast);
void lmk_emit_tupleType(LmkASTOptimizer* this, LmkEmissionPair pair, LmkAst* ast);
void lmk_emit_variableDeclaration(LmkASTOptimizer* this,  LmkAst* variable, LmkEmissionPair pair);
int64_t lmk_emit_typeId(LmkAst* ast);
LmkHashTable* lmk_emit_getSavedTypes();
LmkAst* lmk_emit_locateFunction(LmkASTOptimizer* this, LmkAst* parent, LmkFunctionId* id);

void lmk_emit_staticInitializers(LmkAst* main);
void lmk_emit_mainFunction(LmkASTOptimizer* this, LmkAst* main);
void lmk_emit_typeTable(LmkAst* main);
void lmk_emit_onPanicStub(LmkASTOptimizer* this, LmkAst* main);
void lmk_emit_awaitThreadStub(LmkASTOptimizer* this, LmkAst* main);

#endif
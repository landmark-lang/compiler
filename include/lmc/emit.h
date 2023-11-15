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

/**
 * @brief This is the section of the code that is typically where we initialize all static entities
 * including but not limited to global variables.
 */
extern LmkString* statics;

LmkEmissionPair lmk_emit_base(LmkASTOptimizer* this, LmkAstContext* base);
LmkEmissionPair lmk_emit_class(LmkASTOptimizer* this, LmkAstContext* class);
LmkEmissionPair lmk_emit_enum(LmkASTOptimizer* this, LmkAstContext* ast);
LmkEmissionPair lmk_emit_function(LmkASTOptimizer* this, LmkAstContext* function);
LmkEmissionPair lmk_emit_namespace(LmkASTOptimizer* this, LmkAstContext* namespace);

LmkString* lmk_emit_getIdentifier(LmkAst* ast);
LmkString* lmk_emit_addressOf(LmkAst* ast);

#endif
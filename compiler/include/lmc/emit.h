#ifndef LandmarkCompiler_Emitter_Headers
#define LandmarkCompiler_Emitter_Headers

#include <lmk/types.h>
#include <lmk/string.h>
#include <hashtable.h>
#include <lmc/ast.h>

typedef struct {
	/**
	 * @brief The operation code of the executable instruction represented by this object.
	 */
	byte opcode;

	/**
	 * @brief The left hand side of this instruction.
	 */
	uint32_t lhs;

	/**
	 * @brief The right hand side of this instruction.
	 */
	uint32_t rhs;
}	__attribute__((packed)) LmkInstruction;


typedef struct {
	/**
	 * @brief The current AST the emitter is working on.
	 */
	LmkAst* current;

	/**
	 * @brief The list of all the symbols that have been emitted. We use this to keep track of how much we have 
	 * done and how much more we need to do. 
	 */
	HashTable(LmkString* name, LmkAst* ast)* emitted;

	/**
	 * @brief Whenever we are in a loop, we use this to keep track of the indices of the locations we'd need
	 * to correct right after we parse a loop. This is because until the entire loop body has been compiled and
	 * we know the number of bytes the body occupies 
	 */
	Vec(uint32_t)* corrections;

	/**
	 * @brief This is the value we use to correct the placeholder jump values we put in place while calculating 
	 * jump offsets.
	 */
	uint32_t correction;
}	LmkEmitter;


/**
 * @since 0.0.1
 * @brief A function used to create and initialize a brand new emitter.
 */
LmkEmitter* lmk_emitter_init();

/**
 * @since 0.0.1
 * @brief A function used to emit the symbol table of an application after we have compiled it. Well... how
 * useful is this concept? I wonder. I really do.
 */
LmkString* lmk_emitter_emitSymbolTable(LmkEmitter* this);

#endif // !LandmarkCompiler_Emitter_Headers
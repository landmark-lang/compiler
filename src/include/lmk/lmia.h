#ifndef LandmarkConstants_Opcodes_LMIA_AndStuff
#define LandmarkConstants_Opcodes_LMIA_AndStuff

#include <lmk/types.h>

#define LMK_LMIA_SIGNATURE			0xFADEDCAB

// The version number of the Landmark Intermediate Assembly that we compile to.
#define LMK_LMIA_VERSION			1

// Something like this.
#define LMK_OPCODE(name, size)		inline const byte OP_##name 

// Something like that.
#define LMK_SYMBOL_TYPE(name)		inline const byte SymbolType_##name

/**
 * @brief A single string literal that may be another symbol's name or not.
 */
#define SymbolType_stringLiteral 		3

/**
 * @brief A single floating point literal.
 */
#define SymbolType_floatLiteral			4

/**
 * @brief A single integer literal.
 */
#define SymbolType_intLiteral			5


// Now for the instructions...
/**
 * @brief This opcode is used to mark the start of the body of a given namespace inside LMIA bytecode.
 */
#define OP_startNamespace				1

/**
 * @brief This opcode is used to mark the end of the body of a given namespace inside LMIA bytecode.
 */
#define OP_endNamespace					2

/**
 * @brief This opcode is used to mark the start of the body of a given class inside LMIA bytecode.
 */
#define OP_startClass					3

/**
 * @brief This opcode is used to mark the end of the body of a given class inside LMIA bytecode.
 */
#define OP_endClass						4

/**
 * @brief This opcode is used to mark the start of the symbol table inside a given namespace.
 */
#define OP_startSymbolTable				5

/**
 * @brief This opcode is used to mark the end of the symbol table inside a given namespace.
 */
#define OP_endSymbolTable				6

/**
 * @brief This opcode is used to mark the start of a function.
 */
#define OP_startFunction				7

/**
 * @brief This opcode is used to mark the end of a function.
 */
#define OP_endFunction					8

#endif // !LandmarkConstants_Opcodes_LMIA_AndStuff
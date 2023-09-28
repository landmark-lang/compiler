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

/// This symbol is only valid in the namespace that it was declared
#define SymbolFlag_Internal			(1 << 30)

/// This symbol is only valid in classes that extend IT and itself.
#define SymbolFlag_Classified		(1 << 29)

/// This symbol is only valid inside the class that declared it.
#define SymbolFlag_Exclusive		(1 << 28)

/// This symbol is only valid inside its scope.
#define SymbolFlag_Local			(1 << 27)

/// This symbol can be changed to a new value.
#define SymbolFlag_Mutable			(1 << 26)

/// This symbol is final so all updates are supposed to copy no matter how inefficient or large that might be.
#define SymbolFlag_Final			(1 << 25)

/// This symbol is an asynchronous function that under NORMAL circumstances should return a Runnable<>
#define SymbolFlag_Async			(1 << 24)

/// This symbol is an asynchronous function that returns a Stream<>
#define SymbolFlag_AsyncStream		(1 << 23)

/// This symbol is an asynchronous function that just runs in the background forever.
#define SymbolFlag_AsyncVoid		(1 << 22)

/// This symbol is locked. Essentially, no writing is allowed to it.
#define SymbolFlag_Locked			(1 << 21)

/// This symbol is a native function.
#define SymbolFlag_Native			(1 << 20)

/// This symbol is from an external location
#define SymbolFlag_External			(1 << 19)

/// This is a static symbol. Meaning, it don't be dependent on some Schema to be the instance o' something.
#define SymbolFlag_Static			(1 << 18)

/// This symbol reflects unsafe concepts.
#define SymbolFlag_Unsafe			(1 << 17)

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

/**
 * @brief This opcode is used to mark the start of the body of a given base inside LMIA bytecode.
 */
#define OP_startBase					9

/**
 * @brief This opcode is used to mark the end of the body of a given base inside LMIA bytecode.
 */
#define OP_endBase						10

/**
 * @brief This opcode is used to mark the start of the body of a given attribute inside LMIA bytecode.
 */
#define OP_startAttribute				11

/**
 * @brief This opcode is used to mark the end of the body of a given attribute inside LMIA bytecode.
 */
#define OP_endAttribute					12

/**
 * @brief This opcode is used to mark the start of the body of a given enum inside LMIA bytecode.
 */
#define OP_startEnum					13

/**
 * @brief This opcode is used to mark the end of the body of a given enum inside LMIA bytecode.
 */
#define OP_endEnum						14

#endif // !LandmarkConstants_Opcodes_LMIA_AndStuff
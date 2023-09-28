#ifndef LandmarkConstants_Opcodes_LMIA_AndStuff
#define LandmarkConstants_Opcodes_LMIA_AndStuff

#include <lmk/types.h>

#define LMK_LMIA_SIGNATURE			0xFADEDCAB

// The version number of the Landmark Intermediate Assembly that we compile to.
#define LMK_LMIA_VERSION			1


// The register R0
#define Register_r0					0
#define Register_r1					1
#define Register_r2					2
#define Register_r3					3
#define Register_r4					4
#define Register_r5					5
#define Register_r6					6
#define Register_r7					7
#define Register_r8					8
#define Register_r9					9
#define Register_r10				10
#define Register_r11				11
#define Register_r12				12
#define Register_r13				13
#define Register_r14				14
#define Register_r15				15
#define Register_r16				16
#define Register_r17				17
#define Register_r18				18
#define Register_r19				19
#define Register_bp					20
#define Register_sp					21
#define Register_ep					22
#define Register_rp					23
#define Register_ip					24
#define Register_rFlags				25
#define Register_lp					26

// This means that the value WAS allocated from the stack at some specific index.
#define Storage_StackAllocated		((uint32_t)1 << 31)

// This means that the value is a constant from the constant pool.
#define Storage_ConstantAllocated	((uint32_t)1 << 30)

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

/**
 * @brief The OP code used to mark the start of a variable
 */
#define OP_startVariable				15

/**
 * @brief The OP code used to mark the end of a variable
 */
#define OP_endVariable					16

/**
 * @brief This is the OP code that is used to start the app that is running. It works by calling whatever 
 * function is passed to it using the generated environment variable.
 */
#define OP_enter						17

/**
 * @brief This is the OP code used to concatenate two strings together.
 */
#define OP_stringAdd					18

/**
 * @brief This is the OP code used to add two numeric values.
 */
#define OP_add							19

/**
 * @brief This is the OP code used to subtract the right hand side from the left hand side.
 */
#define OP_subtract						20

/**
 * @brief This is the OP code used to divide the left hand side by the right hand side.
 */
#define OP_divide						21

/**
 * @brief This is the OP code used to multiply the left hand side by the right hand side.
 */
#define OP_multiply						22

/**
 * @brief This is the OP code used to divide the left hand side by the right hand side. However, this does not return any remainder.
 */
#define OP_divideFloor					23

/**
 * @brief This is the OP code used to retrieve the remainder when the left hand side is divided by the right hand side.
 */
#define OP_modulo						24

/**
 * @brief This is the OP code used to raise the left hand side to the power in the right hand side.
 */
#define OP_raiseToPower					25

/**
 * @brief This is the operator that is used to negate the argument supplied to it.
 */
#define OP_negate						26

/// The unary not operation.
#define	OP_bitwiseNot  					27

/// The bitwise and operation
#define	OP_bitwiseAnd					28

/// The bitwise exclusive or operation.
#define	OP_bitwiseXor  					29

/// The bitwise OR operation.
#define	OP_bitwiseOr					30

/// The bitwise left shift operation
#define	OP_bitwiseLeftShift  			31

/// The bitwise right shift operation
#define	OP_bitwiseRightShift			32

/// This is the operator used to cast an object from one type to another. It is denoted with the `as` operator.
#define	OP_typecast 	 				33

/// This is used to check if the value on the left hand side is and instance of the type on the right hand side.
#define	OP_instanceOf 		 			34

/// This is used to initialize an object of a given type and just put it on the stack.
#define	OP_initObject 		 			35

/// This is used to initialize a local variable.
#define	OP_initLocal 		 			36

/// This is used to copy the value inside the right hand side into the location referenced at the left hand side.
#define	OP_copyInto		 				37

/// This is used to move the value on the right hand side into the value on the left hand side. This differs from
/// the copyInto operation because it would always reassign the object reference of the object in the left hand
/// side into that in the right hand side.
#define	OP_moveInto 		 			38

/// The function call instruction. It is used to invoke the function specified by its symbol table reference on the 
/// right hand side.
#define	OP_call 		 				39

/// This is used to call an `async` function.
#define	OP_run 		 					40

/// This is used to call an `async**` function.
#define OP_callStream					41

/// This is used to call a native function.
#define OP_callNative					42

/// This is used to call a native `async` function.
#define OP_runNative					43

/// This is used to call a native `async**` function.
#define OP_streamNative					44

/// This is used to call a native `async*` function.
#define OP_callNativeVoid				45

/// This is used to call a `async*` function.
#define OP_callVoid						46

/// This is used to put a given value on the top of the stack for computational bonuses.
#define OP_push							47

/// This is used to pop the value on the top of the stack into a given memory location.
#define OP_pop							48

/// This is used to save the state of the virtual machine before calling any given function.
#define OP_saveState					49

/// This is used to restore the state of the virtual machine to the previously saved state and then put the 
/// value at the top of the stack of the previous stack frame.
#define OP_return						50

/// This is used to retrieve the reference of a given value and put it inside the target location.
#define OP_loadValue					51

// Fair enough.
#endif // !LandmarkConstants_Opcodes_LMIA_AndStuff
# The Landmark Intermediate Assembly
I'm thinking of featuring about 20 general purpose registers, one instruction pointer register, two stack pointer registers (base and top), one error pointer register, one function pointer register, one flags register (used to store the state of the VM), one lifecycle pointer (a pointer to the lifecycle of the currently executing function), and one return pointer register.  The VM would be register-based and the instruction set architecture would make it possible to access the contents of the stack out of order (as a reasonable optimization) whenever that is necessary — which might as well be rarely to never. The first register r0 is a special register that is used to store the instance of a class function.


# Functions
The runtime of Landmark would not bind methods to classes and just assume that the compiler took care of all that already. At runtime, fields are referenced using numbers rather than names however when the classes are being initialized, we map these numbers to their corresponding fields to enable proper runtime reflection. The Landmark runtime would have a heavily encoded instruction set in the sense that there would be no instructions dedicated to getting constants, getting from stack, or getting from heap. Instead, the value-type operands would be 32-bit numbers prefixed with a byte each that can contain one of multiple values that might mean the operand either lives in a register, in stack, in the constant pool, or in heap (pretty ridiculous, I know). Of course the reason why it is one byte is that if the operand does live in a register, there is no need for the corresponding right hand side.

At compile time, the compiler would emit an instruction that makes any function with the attribute #blocking() perform a context switch to some other available thread. The Landmark scheduling algorithm is pretty much probably going to be nonexistent and the reason for this is that I want to run every thread, fiber, co-routine, or whatever you want to call it to completion IF it contains no blocking functions instead of counterintuitively stopping execution at some point because that is nonsensically wasteful in my opinion.

Whenever a new function is called, the stack pointer is pushed forward by 1 + n (where n is the number of locals) so that no subsequent stack modifying instructions would tamper with any variable slots. By implication, this means that there needs to be an instruction dedicated to loading into slots reserved for local variables.  Hmm-kay, reasonable. All stack references are calculated relative to the base pointer of the function calling them meaning the first local variable in any function would be represented with the slot 0. Simple enough. Like class fields, the names of local variables are also mapped to their indices for better runtime reflection.

# The Structure of an LMIA Executable
Every LMIA executable is organized such that the first 4 bytes represent the unique Landmark signature 0xFADEDCAB (a bit weird for a signature, I know). The next 4 bytes represent the version number of the compiler that built it. After that, comes the bytecode version which is two bytes large. That entire section is referred to as the head. 

This means that the head looks a little something like this in native assembly:
```assembly
db 0xFA, 0xDE, 0xDC, 0xAB
dd 1 
dw 1
```

After the head, we have the symbol table. The symbol table is weird because each entry has a variable length.
For strings, we first emit the string type identifier as a byte, then we follow it up with the length of the string. After that, we push the string itself. For double and integer literals, we first push the type code and THEN we push the literals converted to a big-endian array of bytes.

After the symbol table, we emit the namespaces that are depended upon in order starting from the standard library.

## Emitting classes and bases
When emitting classes and bases, first, we would emit the relevant start instruction (OP_startClass or OP_startBase). After that, we emit an unsigned big endian 32-bit number that represents the flags and scope of the class. We only do this for formality sake and if you choose to remove security features when running the program, this won't change anything. After that, we emit the symbol table reference to the name of the class.

Then we emit a 16-bit number representing the number of attributes on the class. This... is not even funny.
After that, we emit the symbol table indices of all the attributes of the class.
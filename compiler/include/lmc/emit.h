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
	LmkString* value;
	byte type;
}	LmkChunk;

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

	/**
	 * @brief This is the tail section of a Landmark namespace and it contains code that statically initializes
	 * the global variables, and calls the main function.
	 */
	LmkString* staticInitialization;

	/**
	 * @brief This is the file that kind of is the target executable.
	 */
	LmkString* target;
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

/**
 * @since 0.0.1
 * @brief A function used to emit a namespace's code. Honestly... wow.
 */
LmkString* lmk_emitter_emitNamespace(LmkEmitter* this, LmkAst* namespace);

/**
 * @since 0.0.1
 * @brief The catch-all function that first takes in an AST and emits all the code in it. This function really
 * just delegates the result to a function especially suited for the kind of AST. Nothing more, and nothing 
 * less.
 */
LmkString* lmk_emitter_emitSyntaxTree(LmkEmitter* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is used to emit the declaration of an attribute. This only exists because the compiler needs a
 * place to reference whenever an attribute is added to some object by virtue of calling it OR... instantiating
 * a class because in Landmark, attributes ONLY decorate the objects they return. Kind of.
 */
LmkString* lmk_emitter_emitAttributeDeclaration(LmkEmitter* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is used to emit the declaration of a base. BUT... this is only useful when we NEED it to be and
 * this is because of the default implementation bru-ha-ha. It is worth noting that we only emit a base which 
 * has a number of unsatisfiedTemplates to be 0.
 */
LmkString* lmk_emitter_emitBaseDeclaration(LmkEmitter* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is used to emit the declaration of a class. BUT... it is worth noting that we only emit a class 
 * which has the number of templates to be 0.
 */
LmkString* lmk_emitter_emitClassDeclaration(LmkEmitter* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is used to emit the declaration of an enum. We awkwardly carry over enums to runtime but their
 * values are reduced to numbers so there is less of an overhead when working with them and comparing for 
 * equality.
 */
LmkString* lmk_emitter_emitEnumDeclaration(LmkEmitter* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is used to emit the declaration of a variable. This is kind of scope specific. Well... it is 
 * scope specific in the sense that different levels of scope would probably require a different approach to
 * emitting variable declarations but I would try to keep them to a minimal though.
 */
LmkString* lmk_emitter_emitVariableDeclaration(LmkEmitter* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is used to emit the declaration of a function. As interesting as interesting gets, we might just
 * need to modify this function depending on the scope this function is declared at. It is worth noting that only 
 * functions with no templates (with unsubstituted templates left) would be emitted.
 */
LmkString* lmk_emitter_emitFunctionDeclaration(LmkEmitter* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is used to emit the value of an AST that is found to be constant.
 */
LmkString* lmk_emitter_emitConstantValue(LmkEmitter* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is used to lookup a symbol in the symbol table and then emit its index.
 */
LmkString* lmk_emitter_emitSymbolTableIndex(LmkEmitter* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is used to emit an expression from a specific context.
 */
LmkString* lmk_emitter_emitExpression(LmkEmitter* this, LmkAst* context, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is used to emit an operation from a given content.
 */
LmkString* lmk_emitter_emitOperation(LmkEmitter* this, LmkAst* context, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief This is used to initialize a static variable like a variable in a namespace or something else like that after we compile the 
 */
void lmk_emitter_emitStaticInitialization(LmkEmitter* this, LmkAst* var, LmkAst* ast);

#endif // !LandmarkCompiler_Emitter_Headers
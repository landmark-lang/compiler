#ifndef LandmarkSDK_Compiler_AST
#define LandmarkSDK_Compiler_AST 1
#pragma once

// First, we do this.
#include <lmk/types.h>
#include <lmk/hashtable.h>
#include <lmk/vector.h>


struct __LMK_AST;


typedef enum {
	/// @brief This is an expression. This might be unary or binary... any which way. 
	AST_Expression = 1,

	/// @brief This is a 64-bit integer literal.
	AST_IntLiteral,

	/// @brief This is a 128-bit integer literal.
	AST_LongLiteral,

	/// @brief This is a string literal.
	AST_StringLiteral,

	/// @brief This is a null literal.
	AST_NullLiteral,

	/// @brief This is a boolean literal.
	AST_BooleanLiteral,

	/// @brief This is a floating point literal.
	AST_FloatLiteral,

	/// @brief This is an array literal. Technically, it is a List literal.
	AST_ArrayLiteral,

	/// @brief This is a tuple literal.
	AST_TupleLiteral,

	/// @brief This is an object literal. It kinda looks like JSON, but... weird.
	AST_ObjectLiteral,

	/// ?--Parsed
	/// @brief This is a type which comes from a generic template.
	AST_GenericType,

	/// ?--Parsed
	/// @brief This is a variable declaration. It can be at any scope so... it is usually a good idea to check
	/// what scope it might reside.
	AST_VariableDeclaration,

	/// ?--Parsed
	/// @brief This is the declaration of an attribute (those fancy `#thing` things).
	AST_AttributeDeclaration,

	/// ?--Parsed
	/// @brief This is the declaration of a `base`. Technically, it is the declaration of a `basic` type. Which
	/// is in fact a skeletal type that does not feature any fields and only functions.
	AST_BaseDeclaration,

	/// ?--Parsed
	/// @brief This is the declaration of a `class` which in Landmark is basically a concrete type. Classes can 
	/// have properties and methods.
	AST_ClassDeclaration,

	/// ?--Parsed
	/// @brief This is the declaration of an `enum` which is basically an... enumeration of a list of objects 
	/// that do not exactly have any tagged values. What I mean by tagged values is that unlike in probably every
	/// other language, enum variants in Landmark cannot be assigned a concrete value. They are their own value.
	AST_EnumDeclaration,

	/// ?--Parsed
	/// @brief This is the declaration of a function. It is worth noting that functions in Landmark are kind of
	/// scary because their identifiers are not simply their names — no no no — but their entire signature. This
	/// implies that if you wish to use a function somewhere and it is declared as follows:
	/// ```lmk
	/// fn myFun(value: mut string);
	/// ```
	/// When you decide to use this function somewhere else, you are not allowed to ever reference an identifier
	/// that looks like myFun because it does not exist. Yeah, it does not. The thing you can reference is `myFun(mut string)`.
	/// Weird, right?
	AST_FunctionDeclaration,

	/// @brief An abstract syntax tree that represents a function call.
	AST_FunctionCall, 

	/// ?--Parsed
	/// @brief An abstract syntax tree that represents a single namespace.
	AST_Namespace,

	/// @brief An abstract syntax tree that represents the identifier of a variable declared within a scope.
	AST_Identifier,

	/// ?--Parsed
	/// @brief An AST that denotes the annotation of a simple
	AST_Annotation,

	/// @brief An AST that denotes an object reference. Basically some identifier and then a dot.
	AST_ObjectReference,

	/// @brief An AST that denotes a reference to some value at a static access level. Basically, some 
	/// identifier and then a '::'
	AST_StaticReference,

	/// @brief An AST that denotes a range of values. S**t.
	AST_Range,

	/// This is an if block.
	AST_If,
	
	/// This is an else block.
	AST_Else,

	/// Now apart from the more common use case of a `when` control structure inside of a `test` block, there is a certainly peculiar use case that I find very strange.
	/// You see, a when statement can abort the execution of a function at any point in time if a condition is met WITHOUT returning any value. Even if the the function
	/// does not return a `null`. Interesting, right? If you mix that up with `jump` statements, and some `result_i<T is Type>` type, you have some hacky means of error
	/// handling that would catch all errors in any iteration in a loop — that I would never recommend. There are a lot of better ways to handle errors that can be inferred
	/// from the way Landmark does stuff. The best way to take advantage of this behaviour is to create a closure inside of a function and then put the `when` structure
	/// inside the closure. This closure should assert if the result is an error and then do something when it is.  
	AST_When,

	/// A `while` loop. This goes without saying.
	AST_While,

	/// A `forever` loop. In Landmark, this is a structure that was aptly named as such because unless it is broken out
	/// of explicitly, it would go on forever (until the program is terminated).
	AST_Forever,

	/// A compile time alias is something that has been defined with the `define` directive at the namespace Level. It
	/// is usually a shorthand for something else that would be cumbersome to write in its own regard.
	AST_CompileTime,

	/// An abstract syntax tree representing the argument of a function.
	AST_FunctionArgument,

	/// ?--Parsed
	/// @brief This is an AST that represents a function as a type.
	AST_FunctionalType,

	/// ?--Parsed
	/// @brief This is an AST that represents a tuple as a type.
	AST_TupleType,

	/// @brief This is an AST that represents a directive statement.
	AST_Directive
}	LmkAstType;


typedef enum {
	ASTSymbol_Expression = 1,
	ASTSymbol_Literal,
	ASTSymbol_Identifier,
	ASTSymbol_Constructor,
	ASTSymbol_Field,
	ASTSymbol_ClassFunction,
	ASTSymbol_Function,
	ASTSymbol_Parameter,
	ASTSymbol_TypeIdentifier,
}	LmkSymbolType;


typedef enum {
	/// No directives have been used.
	ASTDirective_None,

	/// This is used to break out of a loop. It MIGHT also have a label so we know what loop you're trying to break.
	ASTDirective_Break,

	/// This is used to continue a loop. It just returns control straight to the top of a loop and it is worth noting that this skips the execution of anything after it.
	ASTDirective_Continue,

	/// A `return` statement. The `value` of a return AST is the __value__ it is supposed to return. 
	ASTDirective_Return,

	/// This is a `async` statement. This is used to make any synchronous function asynchronous but as a 
	/// Runnable<T>. A runnable is the default structure used for asynchronous programming and it represents a
	/// single thread of execution that can be waited upon to return its values. For a function to be passed as
	/// a runnable, it is not allowed to have more than 1 argument. If you need it to, pass a List as the arguments.
	ASTDirective_Async,

	/// This is a `async*` statement. This is used to make any synchronous function asynchronous as no return
	/// type. Useful when there is a process that needs to be run in parallel that we however do not really want
	/// to take note of.
	ASTDirective_AsyncVoid,

	/// This is a `defer` statement that was kind of borrowed from Golang. You see, this statement does not execute until the function that declares it has completed. However,
	/// much like one would expect, it actually works both in functions and in routines. That way, the lines between asynchronous and synchronous programming are blurred even
	/// more heavily in Landmark.
	ASTDirective_Defer,

	/// This is a `delete` directive which is used to directly delete an in-place reference of a given variable. It also calls the destructor implementation if it has any. It
	/// would delete a given reference to a variable if that reference is an alias and if it a direct reference, it deletes it altogether. So... try to avoid calling this one
	/// the direct reference to a variable when you desire it to be a shared resource between different async function and/or across packages. 
	ASTDirective_Delete,

	/// This is the `update` directive and it is used to change the memory location that a given identifier is associated with. This should NEVER be used on a variable that has
	/// been initialized if the value it was initialized has not been destroyed using some other alias. The correct way to use this is to create an alias to hand out to other
	/// threads or packages that want to use a public variable.
	///
	/// ```lmk
	/// internal final
	/// let _instance  LibraryModule();
	///
	/// internal
	/// let instance  null;
	///
	/// class LibraryModule {	
	/// 	internal default();
	/// 
	/// 	public static self getInstance() {
	/// 		if ??instance {
	/// 			update instance to _instance; // Make instance an alias of _instance.
	///				lock instance; // Lock the alias so that it is final, and only readable.
	/// 		}
	/// 
	/// 		/* Yeah, now return the locked reference */
	///			return instance;
	/// 	}
	/// }
	/// ```
	ASTDirective_Update,

	/// This is a `lock` directive. A lock permanently directive associates an identifier to its memory location, fixes the value of the memory location,
	/// and makes it such that a variable cannot be cleaned up even when it goes out of scope. It is essentially `locked` in the state it was in.
	ASTDirective_Lock,

	/// This is an `unlock` directive. It is used to open up the state of a variable which was previously locked using the `lock` keyword. This wouldn't make
	/// make a variable that was not declared as `mut`able _mutable_. That would be a sham and security risk. It only works on something that was explicitly locked
	/// with the `lock` keyword. 
	ASTDirective_Unlock,
}	LmkDirective;


typedef enum {
	/// @brief This is something that names a type that is a function. Well... what I mean is that when you declare a 
	/// variable or constant that looks something like `let function: fn(string, int);` this guy is the one that goes
	/// through the pain of keeping your value as is.
	ValueType_Functional = 20,

	/// @brief Landmark-y speak for this is an instance of a class so you can suck it.
	ValueType_Concrete = 40,

	/// @brief This is a tuple as a type. Basically it would look something like `tuple(int, string)`.
	ValueType_Tuple = 60,

	/// @brief This denotes a type that is the identifier for some placeholder type that would probably come
	/// around later.
	ValueType_Template = 80,
}	LmkValueType;


typedef enum {
	ASTScope_Local = (1 << 1),

	/// This is something that is exported to the outside of the namespace. Even without manual importation.
	ASTScope_Declared = (1 << 2),

	/// This is something that can only be used in the namespace itself. You are not allowed to touch it. 
	ASTScope_Internal =	(1 << 3),

	/// This is something that can only be used and accessed inside of the `base`, `class`, or `attr` that declares
	/// it. 
	ASTScope_Exclusive = (1 << 4),

	/// This is something that can only be used and accessed inside of the `base`, `class`, or `attr` that declares
	/// it and any other classes, bases, or attributes that inherit from it. 
	ASTScope_Classified	= (1 << 5),

	/// This is something that can be used and accessed by everyone. 
	ASTScope_Public = (1 << 12),
}	LmkAstScope;


typedef enum {
	/// This represents an object that can have a null value.
	ASTFlag_Nullable = (1 << 30),

	/// This represents an unsafe operation.
	ASTFlag_Unsafe = (1 << 29),

	/// This is a mutable AST in some ways.
	ASTFlag_Mutable = (1 << 28),

	/// The pointer this AST represents cannot be assigned to any other variable.
	ASTFlag_Final = (1 << 27),

	/// This is a symbol in a class that exists in static context. Meaning, it is typically the same for all instances
	/// and it is bound to the class.
	ASTFlag_Static = (1 << 26),

	/// This has been locked at this point in time.
	ASTFlag_Locked = (1 << 25),

	/// This is a way of moving a variable into a given scope. This is kind of like the borrow checker semantics
	/// except you specify WHEN you actually want a value to be moved and not when you don't. I feel like this
	/// is more convenient.
	ASTFlag_Moved = (1 << 24),

	/// This means that this is something declared in some library that is written in another — which is 
	/// more than likely — a native language. 
	ASTFlag_External = (1 << 23),

	/// This is an asynchronous function that contains blocking code. This should return a Runnable<T> usually.
	ASTFlag_Async = (1 << 22),

	/// This is an asynchronous function that contains blocking code but handled using an event-driven approach.
	/// This should usually result in a Stream<T>.
	ASTFlag_AsyncStream = (1 << 21),

	/// A computation bound asynchronous function.
	ASTFlag_AsyncVoid = (1 << 20),

	/// A native class. This is used to understand how to emit the C code for a given class.
	ASTFlag_Native = (1 << 19),
}	LmkAstFlag;


typedef enum {
	/// This is an addition operation...
	ASTOp_Addition = 1,

	/// This is a subtraction operation.
	ASTOp_Subtract,

	/// This is a division operation.
	ASTOp_Divide,

	/// This is a divider and floor operation.
	ASTOp_DivideFloor,

	/// This is a multiplication operation
	ASTOp_Multiply,

	/// This is a modulus operation
	ASTOp_Modulo,

	/// This is a raise to power operation
	ASTOp_RaiseToPower,

	/// The unary negation operation
	ASTOp_UnaryNegate,

	/// Is the left hand side greater than the right hand side?
	ASTOp_Lesser,

	/// Is the left hand side less than or equal to the right hand side?
	ASTOp_LesserOrEqual,

	/// Is the left hand side greater than the right hand side?
	ASTOp_Greater,

	/// Is the left hand side greater than or equal to the right hand side?
	ASTOp_GreaterOrEqual,

	/// Do the two conditions at the left hand and right hand side need to be true?
	ASTOp_ConditionalAnd,

	/// Does either of the two conditions on the left or right hand side need to be true?
	ASTOp_ConditionalOr,

	/// Is the left hand side equivalent to the right hand side?
	ASTOp_Equals,

	/// Is the left hand not equal to the right hand side?
	ASTOp_NotEquals,

	/// The unary not operation
	ASTOp_Not,

	/// The bitwise and operation
	ASTOp_And,

	/// The bitwise exclusive or operation.
	ASTOp_Xor,

	/// The bitwise OR operation.
	ASTOp_Or,

	/// The bitwise left shift operation
	ASTOp_LeftShift,

	/// The bitwise right shift operation
	ASTOp_RightShift,

	/// This is the `is` keyword which is used to check if the type of a given variable during runtime is what
	/// is expected of an operation.
	ASTOp_InstanceOf,

	/// This is the `as` keyword which is used to cast an object from a given type to another.
	ASTOp_Typecast,

	/// This is the operator used to check if a given field or function is defined in a given object. You see, this is
	/// equivalent to the JS `!` expression and is denoted be a prefixed '??'
	ASTOp_UnaryIsNull,

	/// This is the operator that is used as a shorthand for when a value is required when null. If the left hand side is null,
	/// it would return the right hand side.
	ASTOp_TernaryWhenNull,

	/// This is an operation that represents the '.' subscripting of a tuple item.
	ASTOp_TupleDereference,

	/// This operation represents an object reference.
	ASTOp_ObjectReference,

	/// This operation represents a static reference.
	ASTOp_StaticReference,

	/// This is a subscript operation. This might be something uncomplicated an not complex.
	ASTOp_SubscriptGet,

	/// This is a subscript set operation... a subscript operation followed by an assignment symbol.
	ASTOp_SubscriptSet,

	/// @brief An inline assignment
	ASTOp_InlineAssign = (1 << 28),

	/// This is the operator that is used for a constructive assignment.
	ASTOp_AssignConstruct = ASTOp_InlineAssign | ASTOp_Equals,

	/// This is the operator that is used for additive assignment.
	ASTOp_AssignAdd = ASTOp_Addition | ASTOp_InlineAssign,

	/// This is the operator that is used for subtractive assignment.
	ASTOp_AssignSubtract = ASTOp_Subtract | ASTOp_InlineAssign,

	/// This is the operator that is used for a multiplicative assignment.
	ASTOp_AssignMultiply = ASTOp_Multiply | ASTOp_InlineAssign,

	/// This is the operator that is used for a remainder assignment.
	ASTOp_AssignRemainder = ASTOp_Modulo | ASTOp_InlineAssign,

	/// This is the operator that is used for a divisive assignment.
	ASTOp_AssignDivide = ASTOp_Divide | ASTOp_InlineAssign,
}	LmkOp;


typedef struct {
	/**
	 * @brief What is the alias of this variable? An Identifier unique to 
	 */
	LmkValueType type;
	LmkString* typename;
	struct __LMK_AST* typeClass;

	/**
	 * @brief A number representing the location in memory this variable would be stored during runtime.
	 */
	uint32_t location;

	/**
	 * @brief The namespace that locked this variable.
	 */
	struct __LMK_AST* locker;

	/**
	 * @brief The initial value of this AST.
	 */
	struct __LMK_AST* initialValue;
}	LmkVariable;


typedef struct {
	/**
	 * @brief What is the alias of this variable? An Identifier unique to 
	 */
	LmkValueType type;

	/**
	 * @brief The name of the type of this variable.
	 */
	LmkString* typename;

	/**
	 * @brief The type of this variable.
	 */
	struct __LMK_AST* typeClass;

	/**
	 * @brief The variable specifically that this identifier tags (if there be any).
	 */
	struct __LMK_AST* tagged;
}	LmkIdentifier;

typedef struct {
	/// @brief The list of entries inside this template.
	Vec(LmkAst<LmkGenericType>*)* list;

	/// @brief The number of entries in this template that are not satisfied.
	uint32_t unsatisfiedEntries;

	/// @brief Is this a template declaration or utilization?
	boolean isDeclaration;

	/// @brief The string representation of this template's raw form.
	LmkString* value;
}	LmkTemplate;


typedef struct {
	/**
	 * @brief The ID of a function without the signature.
	 */
	LmkString* tag;

	/**
	 * @brief The signature of a function which is the type information in its parenthesis prefixed by an fn
	 * meaning it usually looks something like... fn(mut string, int, byte) and if you think that looks familiar
	 * well you are right, it does. It basically looks like the declaration of a function as a value.
	 */
	LmkString* signature;

	/**
	 * @brief The template that might be bound with this function as its it.
	 */
	LmkTemplate* template;

	/**
	 * @brief Does this function ID invoke a constructor?
	 */
	boolean constructor;

	/**
	 * @brief The parameters of this function.
	 */
	Vec(LmkAst*<LmkType T>)* params;
}	LmkFunctionId;


typedef struct {
	LmkString* signature;
	Vec(LmkAst<LmkType T>*)* params;
	uint32_t flags;
}	LmkFunctionalType;


typedef struct {
	/// @brief For the list of possibilities we kept as a value, should we allow, or disallow?
	boolean disallow;

	/// @brief The list of entires that can be considered filters for this Template. 
	Vec(LmkAst*)* filters;
}	LmkGenericType;


typedef struct {
	/**
	 * @brief This is the ID of the function when taken away from its signature.
	 */
	LmkString* tag;

	/**
	 * @brief This is the ID of the function when only the signature is left.
	 */
	LmkString* signature;

	/**
	 * @brief This keeps track of the number of variables local to this function.
	 */
	uint32_t locals;

	/**
	 * @brief This is the type of value that this function returns as.
	 */
	LmkValueType type;

	/**
	 * @brief This is the name of the type of this function.
	 */
	LmkString* typename;

	/**
	 * @brief This is the abstract syntax tree that denotes the return type of this function.
	 */
	struct __LMK_AST* returnType;

	/**
	 * @brief These is the template on this function.
	 */
	LmkTemplate* template;

	/**
	 * @brief These are the parameters on this Abstract syntax tree.
	 */
	Vec(LmkAst*)* params;

	/**
	 * @brief The block of code that represents the children of this function.
	 */
	Vec(LmkAst*)* children;
}	LmkFunction;

typedef struct {
	/**
	 * @brief The else branch of this thing.
	 */
	struct __LMK_AST* elseBranch;

	/**
	 * @brief The condition of this control structure.
	 * 
	 */
	struct __LMK_AST* condition;

	/**
	 * @brief The block of code that represents the children of this function.
	 */
	Vec(LmkAst*)* children;
}	LmkIf;


typedef struct {
	/**
	 * @brief The particular function that this invokes.
	 */
	struct __LMK_AST* parent;

	/**
	 * @brief The function ID of this function call.
	 */
	LmkFunctionId* id;

	/**
	 * @brief This is the name of the type of this function.
	 */
	LmkString* typename;

	/**
	 * @brief This is the abstract syntax tree that denotes the return type of this function.
	 */
	struct __LMK_AST* returnType;

	/**
	 * @brief These is the template on this function.
	 */
	LmkTemplate* template;

	/**
	 * @brief These are the parameters on this Abstract syntax tree.
	 */
	Vec(LmkAst*)* params;
}	LmkFunctionCall;

typedef struct {
	LmkString* tag;
	LmkTemplate* template;
	Vec(LmkAst*)* functions;
}	LmkBase;


typedef struct {
	/// @brief This is where we store the base class that is being implemented inside of a base 
	/// implementation body so we can reference it when need be.
	struct __LMK_AST* base;
	LmkTemplate* template;
	Vec(LmkAst*)* children;
	uint32_t fields;

	/**
	 * @brief The bases that this class implements.
	 */
	Vec(LmkAst*)* dependencies;

	/**
	 * @brief The original class of this class. This is typically only useful after generic substitutions as a
	 * method to check for generic downcasting.
	 */
	struct __LMK_AST* original;

	/// @brief The unique identifier of this class, without any template bru-ha-ha.
	LmkString* tag;
}	LmkClass;


typedef struct {
	uint32_t variants;
	Vec(LmkAst*)* children;
}	LmkEnum;


typedef struct {
	struct __LMK_AST* lhs;
	struct __LMK_AST* rhs;
	LmkOp op;
	struct __LMK_AST* typeClass;
	LmkValueType type;
	LmkString* typename;
}	LmkExpression;


typedef struct {
	struct __LMK_AST* arg1;
	struct __LMK_AST* arg2;
	LmkDirective dir;
}	LmkStatement;


typedef struct {
	Vec(LmkAst*)* children;
	uint32_t globals;
}	LmkNamespace;


typedef struct __LMK_AST {
	/// @brief The exact line of code this AST starts taking shape.
	uint32_t line;

	/// @brief The exact column on line where this AST starts taking shape.
	uint32_t column;

	/// @brief The type of this AST.
	LmkAstType type;

	/**
	 * @brief The flags associated with this AST.
	 */
	uint32_t flags;

	/**
	 * @brief The attributes of this parameter, class, enum, or whatever.
	 */
	Vec(LmkAst*)* attributes;

	/**
	 * @brief The alias of this abstract syntax tree.
	 */
	LmkString* alias;

	/**
	 * @brief The scope of this AST.
	 */
	uint32_t scope;

	/// @brief The type of the dereferenced/unboxed value of this AST (kept here because of expressions, static accesses, and property accesses)
	LmkAstType resolvedType;

	/// @brief The full path to the file where this AST resides.
	LmkString* source;

	/// @brief The identifier of this AST. Only used when this is an AST that CAN be identified.
	LmkString* id;

	/// @brief The namespace this AST lives inside of.
	struct __LMK_AST* context;

	/// @brief The ast that is the parent of this one when we look at it logically.
	struct __LMK_AST* parent;

	/// @brief What kind of symbol is this?
	LmkSymbolType symbolType;

	/// @brief The value of this AST.
	union __value {
		LmkVariable* asValue;
		LmkFunction* asFunction;
		LmkBase* asBase;
		LmkClass* asClass;
		LmkExpression* asExpression;
		LmkStatement* asDirective;
		LmkEnum* asEnum;
		LmkFunctionCall* asFunctionCall;
		LmkFunctionalType* asFunctionalType;
		LmkNamespace* asNamespace;
		LmkGenericType* asGenericType;
		LmkIdentifier* asIdentifier;
		LmkIf* asIf;
		struct __LMK_AST* asArgument;

		Vec(LmkAst*)* children;
	}	value;
}	LmkAst;

/**
 * @since 0.0.1
 * @brief This is a function used to initialize an abstract syntax tree.
 */
LmkAst* lmk_ast_init(LmkAstType type, LmkAst* parent, LmkAst* context, uint32_t line, uint32_t column);

/**
 * @since 0.0.1
 * @brief Add this child to this AST.
 */
void lmk_ast_addChild(LmkAst* this, LmkAst* ast);

/**
 * @since 0.0.1
 * @brief Get the parent function of this AST in its existential hierarchy.
 */
LmkAst* lmk_ast_getParentFunction(LmkAst* this);

/**
 * @since 0.0.1
 * @brief Look for a given child in an AST with this as a value.
 */
LmkAst* lmk_ast_getChild(LmkAst* this, LmkString* id, boolean recursive);
#endif 
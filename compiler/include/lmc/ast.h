#ifndef LandmarkInternal_Compiler_AST
#define LandmarkInternal_Compiler_AST

#include <lmk/vector.h>
#include <lmk/types.h>
#include <lmk/string.h>

/// ?--Parsed
/// Any unused abstract syntax tree that neither represents a value nor operation.
#define	LmkAstType_Unused  				(0)

/// ?--Parsed
/// Any abstract syntax tree that represents an expressive statement. For instance, it could be:
/// `a + b`, `!a`, `a  b`, `a | b`, `a.value ** 2`, and so on. Basically it is any boolean, arithmetic, or
/// algebraic expression.
#define	LmkAstType_Expression 			(1)

/// This is any given syntax tree that represents a collection of 2 or more expressions. It can be considered
/// that this translates to 1 line of code that usually does something like an assignment or something.
#define	LmkAstType_Statement 			(2)

/// ?--Parsed
/// An abstract syntax tree that represents a list of arguments or parameters in a function call or function
/// declaration internally.
#define	LmkAstType_Parametric			(3)

/// ?--Parsed
/// This is a function's declaration. It is usually in the format `function (param0: typename) {/* Body */}`.
/// Where body is a block of code. For the abstract syntax tree,the declaration and modifiers are the abstract
/// syntax tree itself, the parameters are the left hand side, and the function body is the right hand side.
#define	LmkAstType_FunctionDeclaration  (4)

/// ?--Parsed
/// This is a function's call and it is what happens so that one function can run the executable body of code.
#define	LmkAstType_FunctionCall   		(5)

/// ?--Parsed
/// This is the type of abstract syntax tree that represents a `class` declaration and body.
#define	LmkAstType_ClassDefinition  	(6)

/// This is the type of abstract syntax tree that represents an attribute's definition and declaration. 
#define	LmkAstType_AttributeDefinition  (7)

/// ?--Parsed
/// This is the type of abstract syntax tree that represents a `base`'s declaration and definition.
#define	LmkAstType_BaseDefinition 		(8)

/// ?--Parsed
/// This is the topmost AST that contains all children ASTs for a single namespace. 
#define	LmkAstType_Namespace  			(9)

/// ?--Parsed
/// This starts with the `$` operator and it is usually used to start a label. A label is used to either identify a loop
/// or to mark a certain region in a function. For the latter use case, you would want to pair it up with the `jump`
/// keyword which should technically be paired with some... "CONTROL FLOW" logic.
#define	LmkAstType_Label 				(10)

/// ?--Parsed
/// This is an AST that annotates another one. It usually starts with a `#` and the name that follows MUST be a valid `attr`.
/// Think of this kind of like how you handle the annotations you make on Landmark objects in Landmark.
#define	LmkAstType_Annotation  			(11)

/// ?--Parsed
/// This is an AST that is a boolean literal.
#define	LmkAstType_Boolean 				(12)

/// ?--Parsed
/// This is an AST that is an integer literal. In Landmark, there are only two types of integers: the `int` 64-bit and the `very_long`
/// 128-bit integer.
#define	LmkAstType_Integer 				(13)

/// ?--Parsed
/// This is a floating point literal.
#define	LmkAstType_Float  				(14)

/// ?--Parsed
/// This is a string literal.
#define	LmkAstType_String  				(15)

/// ?--Parsed
/// This is the null value. It is typically a value that can only be assigned to non-null types.
#define	LmkAstType_Null					(16)

/// ?--Parsed
/// This is an identifier for some object. Kind of.
#define	LmkAstType_Identifier  			(17)

/// ?--Parsed
/// This is an AST that declares a variable. It is usually in the form `let (mut) (final) identifier ( SomeValue);`.
/// For a variable declaration, the RHS is usually equals to the value it was assigned if it was initialized. If
/// it however was not, the RHS would be none.
#define	LmkAstType_VariableDeclaration  (18)

/// ?--Parsed
/// This is an ast that is used to show that the type of a given parameter or variable is functional. Functional 
/// in the sense that it is a function.
#define	LmkAstType_FunctionalType		(19)

/// ?--Parsed
/// This is an include statement that imports only specified stuff and their dependencies to the namespace that requires them.
#define	LmkAstType_From  				(20)

/// ?--Parsed
/// This is the definition of a given template which should look something like `<type T is(Something)>` 
/// or `<type T>` or `<type T ==(Valid, Valid2)>` or `<type T ==(Valid1, Valid2) !=(Ban1, Ban2, Ban3)>`
#define	LmkAstType_TemplateDefinition	(21)

/// ?--Parsed
/// This is basically the usage of an already defined template. It usually looks something like `<int>` or `<SomeClass>`
#define	LmkAstType_TemplateUtilization  (22)

// ?--Parsed
/// Basically, anything in a class body that can be called by appending a dot operator to the tail of an
/// identifier. We expect to see something else on the other side too.
#define	LmkAstType_ObjectReference 		(23)

/// ?--Parsed
/// This is an array literal which looks like...
/// ```lmk
/// let arr: array<int> = [1, 2, 3];
/// ```
#define	LmkAstType_ArrayLiteral			(24)

/// ?--Parsed
/// This is the literal of a map or a map body. This can typically be represented like a JSON object.
/// ```
/// let map = {
/// 	"key": 1 // Value.
/// };
/// ``` 
#define	LmkAstType_MapLiteral			(25)

/// ?--Parsed
/// This is a single key-value pair from a map-type literal. It is worth noting that this is only valid for map-types
/// and is kind of only used internally. I wonder.
#define	LmkAstType_KeyPair				(26)

/// ?--Parsed
/// This is an operation that involves the implementation of a base for a class or another base. It starts with
/// `use` and generally looks like `use (something) for (something else)`.
#define	LmkAstType_BaseImplementation  	(27)

/// ?--Parsed
/// This is the declaration of a tuple in Landmark.
#define	LmkAstType_TupleLiteral 		(28)

/// ?--Parsed
/// Is this the identifier for a type?
#define	LmkAstType_TypeIdentifier		(29)

/// ?--Parsed
/// This is an if block.
#define	LmkAstType_If  					(30)

/// ?--Parsed
/// This is an else block.
#define	LmkAstType_Else  				(31)

/// ?--Parsed
/// Now apart from the more common use case of a `when` control structure inside of a `test` block, there is a certainly peculiar use case that I find very strange.
/// You see, a when statement can abort the execution of a function at any point in time if a condition is met WITHOUT returning any value. Even if the the function
/// does not return a `null`. Interesting, right? If you mix that up with `jump` statements, and some `result_i<T is Type>` type, you have some hacky means of error
/// handling that would catch all errors in any iteration in a loop — that I would never recommend. There are a lot of better ways to handle errors that can be inferred
/// from the way Landmark does stuff. The best way to take advantage of this behaviour is to create a closure inside of a function and then put the `when` structure
/// inside the closure. This closure should assert if the result is an error and then do something when it is.  
#define	LmkAstType_When  				(32)

/// ?--Parsed
/// A `while` loop. This goes without saying.
#define LmkAstType_While				(33)

/// ?--Parsed
/// A `forever` loop. In Landmark, this is a structure that was aptly named as such because unless it is broken out
/// of explicitly, it would go on forever (until the program is terminated).
#define LmkAstType_Forever				(34)

/// A compile time alias is something that has been defined with the `define` directive at the namespace Level. It
/// is usually a shorthand for something else that would be cumbersome to write in its own regard.
#define LmkAstType_CompileTimeAlias		(35)

/// ?--Parsed
/// A reference to the instance of this class. This is actually just a `this` keyword and nothing more.
#define LmkAstType_StaticReference		(36)

/// ?--Parsed
/// A reference to a member inside of a tuple. Typically, when it is a class object.
#define LmkAstType_TupleType			(37)

/// ?--Parsed
/// A reference to a a declaration of an enum and its body.
#define LmkAstType_EnumDeclaration		(38)

/// ?--Parsed
/// A reference to any child inside of an enum that can represent one of its variants.
#define LmkAstType_EnumVariant			(39)


/// A pattern matching AST. This is like a switch statement but on steroids. Rust has them too.
#define LmkAstType_MatchBlock			(40)

/// A peculiar AST because it can only be found inside a match block... really. So... we good.
#define LmkAstType_InValueRange			(41)




/// This is used to mark abstract syntax trees that should really not perform any operations in their scope or
/// cannot perform any 
#define	LmkAstOp_None 					(0)

/// ?--Parsed
/// This operation contains an inline assignment. If the operand is JUST this, then it is treated like it is 
/// `` operator.
#define	LmkAstOp_InlineAssign   		(1 << 28)

/// ?--Parsed
/// This is an addition operation...
#define	LmkAstOp_Addition  				(1)

/// ?--Parsed
/// This is a subtraction operation.
#define	LmkAstOp_Subtract  				(2)

/// ?--Parsed
/// This is a division operation.
#define	LmkAstOp_Divide  				(3)

/// ?--Parsed
/// This is a divider and floor operation.
#define	LmkAstOp_DivideFloor  			(4)

/// ?--Parsed
/// This is a multiplication operation
#define	LmkAstOp_Multiply  				(5)

/// ?--Parsed
/// This is a modulus operation
#define	LmkAstOp_Modulo  				(6)

/// ?--Parsed
/// This is a raise to power operation
#define	LmkAstOp_RaiseToPower  			(7)

/// ?--Parsed
/// The unary negation operation
#define	LmkAstOp_UnaryNegate  			(8)

/// ?--Parsed
/// Is the left hand side greater than the right hand side?
#define	LmkAstOp_Lesser					(10)

/// ?--Parsed
/// Is the left hand side less than or equal to the right hand side?
#define	LmkAstOp_LesserOrEqual  		(11)

/// ?--Parsed
/// Is the left hand side greater than the right hand side?
#define	LmkAstOp_Greater				(12)

/// ?--Parsed
/// Is the left hand side greater than or equal to the right hand side?
#define	LmkAstOp_GreaterOrEqual  		(13)

/// ?--Parsed
/// Do the two conditions at the left hand and right hand side need to be true?
#define	LmkAstOp_ConditionalAnd  		(14)

/// ?--Parsed
/// Does either of the two conditions on the left or right hand side need to be true?
#define	LmkAstOp_ConditionalOr  		(15)

/// ?--Parsed
/// Is the left hand side equivalent to the right hand side?
#define	LmkAstOp_Equals 				(16)

/// ?--Parsed
/// Is the left hand not equal to the right hand side?
#define	LmkAstOp_NotEquals  			(17)

/// ?--Parsed
/// The unary not operation
#define	LmkAstOp_Not  					(18)

/// ?--Parsed
/// The bitwise and operation
#define	LmkAstOp_And					(19)

/// ?--Parsed
/// The bitwise exclusive or operation.
#define	LmkAstOp_Xor  					(20)

/// ?--Parsed
/// The bitwise OR operation.
#define	LmkAstOp_Or						(21)

/// ?--Parsed
/// The bitwise left shift operation
#define	LmkAstOp_LeftShift  			(22)

/// ?--Parsed
/// The bitwise right shift operation
#define	LmkAstOp_RightShift				(23)

/// ?--Parsed
/// This is the `::` operator and it usually means we want to fetch something from static context.
#define	LmkAstOp_StaticReference 		(24)

/// ?--Parsed
/// This is the `.` operator and it usually means we want to retrieve an object field or method.
#define	LmkAstOp_ObjectReference  		(25)

/// ?--Parsed
/// This is the operator used to check if a given field or function is defined in a given object. You see, this is
/// equivalent to the JS `!` expression and is denoted be a prefixed '??'
#define	LmkAstOp_UnaryIsNull			(26)

/// This is the operator that is used as a shorthand for when a value is required when null. If the left hand side is null,
/// it would return the right hand side.
#define	LmkAstOp_TernaryWhenNull  		(27)

/// ?--Parsed
/// This is the operator used to cast an object from one type to another. It is denoted with the `as` operator.
#define	LmkAstOp_Typecast  				(28)

/// ?--Parsed
/// This is used to check if the value on the left hand side is and instance of the type on the right hand side.
#define	LmkAstOp_InstanceOf  			(29)



/// ?--Parsed
/// This is local to a function or a block.
#define	LmkAstScope_Local		(1 << 1)

/// ?--Parsed
/// This is something that is exported to the outside of the namespace. Even without manual importation.
#define	LmkAstScope_Declared 	(1 << 2)

/// ?--Parsed
/// This is something that can only be used in the namespace itself. You are not allowed to touch it. 
#define	LmkAstScope_Internal 	(1 << 3)

/// ?--Parsed
/// This is something that can only be used and accessed inside of the `base`, `class`, or `attr` that declares
/// it. 
#define	LmkAstScope_Exclusive 	(1 << 10)

/// ?--Parsed
/// This is something that can only be used and accessed inside of the `base`, `class`, or `attr` that declares
/// it and any other classes, bases, or attributes that inherit from it. 
#define	LmkAstScope_Classified	(1 << 11)

/// ?--Parsed
/// This is something that can be used and accessed by everyone. 
#define	LmkAstScope_Public 		(1 << 12)



/// ?--Parsed
/// This function or object that does something particularly unsafe from an unsafe concept or such.
#define	LmkAstFlag_Unsafe  		(1 << 29)

/// ?--Parsed
/// This is a mutable AST in some ways.
#define	LmkAstFlag_Mutable  	(1 << 28)

/// ?--Parsed
/// The pointer this AST represents cannot be assigned to any other variable.
#define	LmkAstFlag_Final  		(1 << 27)

/// ?--Parsed
/// This is a symbol in a class that exists in static context. Meaning, it is typically the same for all instances
/// and it is bound to the class.
#define	LmkAstFlag_Static  		(1 << 26)

/// This has been locked at this point in time.
#define	LmkAstFlag_Locked  		(1 << 25)

/// ?--Parsed
/// This means that this implementation, class, base, function, etc is native to the virtual machine.
#define	LmkAstFlag_Native  		(1 << 24)

/// ?--Parsed
/// This means that this is something declared in some library that is written in another — which is 
/// more than likely — a native language. 
#define	LmkAstFlag_External  	(1 << 23)

/// ?--Parsed
/// This is an asynchronous function that contains blocking code. This should return a Runnable<T> usually.
#define	LmkAstFlag_Async  		(1 << 22)

/// ?--Parsed
/// This is an asynchronous function that contains blocking code but handled using an event-driven approach.
/// This should usually result in a Stream<T>.
#define	LmkAstFlag_AsyncStream 	(1 << 21)

/// ?--Parsed
/// A computation bound asynchronous function.
#define	LmkAstFlag_AsyncVoid 	(1 << 20)



/// ?--Parsed
/// No directives have been used.
#define	LmkAstDirective_None 		(0)

/// ?--Parsed
/// This is a statement that needs us to jump to some label and it is worth noting that this skips the execution of anything in-between them.
#define	LmkAstDirective_Jump 		(1)

/// ?--Parsed
/// This is used to break out of a loop. It MIGHT also have a label so we know what loop you're trying to break.
#define	LmkAstDirective_Break  		(4)

/// ?--Parsed
/// This is used to continue a loop. It just returns control straight to the top of a loop and it is worth noting that this skips the execution of anything after it.
#define	LmkAstDirective_Continue  	(5)

/// ?--Parsed
/// A `return` statement. The `value` of a return AST is the __value__ it is supposed to return. 
#define	LmkAstDirective_Return  	(7)

/// ?--Parsed
/// This is `test` as a directive that is used to check if the value of a given variable inherits from an error 
/// class or is an instance of an error class. 
#define	LmkAstDirective_Test		(8)

/// ?--Parsed
/// This is a `block` statement. You see, this is what functions call when they want to wait for a async to complete before they progress in execution. It is kind of
/// their own version of an `await` statement. I did not use the same name so I can paint a very clear mental image on what is really going on. It doesn't run the process
/// of another thread in the background. Nope. it's far from it. What happens is akin to giving control of the function's context to the async function that it is blocking for.
#define	LmkAstDirective_Block 		(10)

/// ?--Parsed
/// This is a `defer` statement that was kind of borrowed from Golang. You see, this statement does not execute until the function that declares it has completed. However,
/// much like one would expect, it actually works both in functions and in routines. That way, the lines between asynchronous and synchronous programming are blurred even
/// more heavily in Landmark.
#define	LmkAstDirective_Defer		(11)

/// ?--Parsed
/// This is a `delete` directive which is used to directly delete an in-place reference of a given variable. It also calls the destructor implementation if it has any. It
/// would delete a given reference to a variable if that reference is an alias and if it a direct reference, it deletes it altogether. So... try to avoid calling this one
/// the direct reference to a variable when you desire it to be a shared resource between different async function and/or across packages. 
#define	LmkAstDirective_Delete  	(12)

/// ?--Parsed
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
#define	LmkAstDirective_Update  	(16)

/// ?--Parsed
/// This is a `lock` directive. A lock permanently directive associates an identifier to its memory location, fixes the value of the memory location,
/// and makes it such that a variable cannot be cleaned up even when it goes out of scope. It is essentially `locked` in the state it was in.
#define	LmkAstDirective_Lock  		(17)

/// ?--Parsed
/// This is an `unlock` directive. It is used to open up the state of a variable which was previously locked using the `lock` keyword. This wouldn't make
/// make a variable that was not declared as `mut`able _mutable_. That would be a sham and security risk. It only works on something that was explicitly locked
/// with the `lock` keyword. 
#define	LmkAstDirective_Unlock		(18)

/// ?--Parsed
/// This is an `take` directive. It is used to assume ownership of a variable at a given scope. If you wish to
/// automatically collect a variable to a given scope but use it afterwards... take is your best option because
/// it would kind of do that Rust thing and bind the lifetime of the object to your function you `took` it from.  
#define	LmkAstDirective_Take		(19)



/// ?--Parsed
/// This symbol is a namespace
#define	LmkSymbolType_Namespace 	(0)

/// ?--Parsed
/// This symbol is a closure. Basically, a function inside a function.
#define	LmkSymbolType_Closure		(1)

/// ?--Parsed
/// This symbol is a class.
#define	LmkSymbolType_Class		 	(2)

/// ?--Parsed
/// This symbol is a method.
#define	LmkSymbolType_Method 		(3)

/// ?--Parsed
/// This is an attribute declaration.
#define	LmkSymbolType_Attribute	 	(4)

/// ?--Parsed
/// This is a base declaration.
#define	LmkSymbolType_Base		 	(5)

/// ?--Parsed
/// A list of symbols separated by a comma
#define	LmkSymbolType_List			(6)

/// ?--Parsed
/// This is a literal
#define	LmkSymbolType_Literal 	 	(7)

/// ?--Parsed
/// This is a variable identifier
#define	LmkSymbolType_Identifier	(8)

/// ?--Parsed
/// This is a mathematical expression.
#define	LmkSymbolType_Expression	(9)

/// ?--Parsed
/// This is a base declaration.
#define	LmkSymbolType_Enum		 	(10)

/// ?--Parsed
/// This is a field in a class. We use this sha to know what is up when emitting later on so that we do not
/// forget to extrapolate the reference from its associated object.
#define	LmkSymbolType_ClassField	(11)

/// ?--Parsed
#define	LmkSymbolType_Parameter	(104)

/// ?--Parsed
/// This has nothing inside of it.
#define	LmkSymbolType_None 		 	(999)


typedef struct __LMK_AST {
	uint32_t symbolType;

	/// The exact line number that this abstract syntax tree comes from.
	size_t line;

	/// The exact column in said line that this abstract syntax tree comes from.
	size_t column;

	/// The fully qualified data type of this symbol. This should usually look something like `std::memory::arena_i`
	LmkString* dataType;

	/// The fully qualified Landmark compliant typename of this data type. Usually something along the lines of
	/// `std::lmk::object_i`.
	LmkString* typeName;

	/// The fully qualified identifier of this symbol. This usually appends the full name of the function, 
	/// namespace, class, attribute, or base it is local to, the resolved type templates, and stuff like that.
	LmkString* alias;

	/// Does this abstract syntax tree represent a mutable symbol/object?
	boolean mutable;

	/// Was the symbol this abstract syntax tree represents imported directly? This is just asking if it was
	/// picked up using a `from "self://ya/ya" include ( YaYa, YaYaYa );` import directive.
	boolean importedDirectly;

	/// The type of this Abstract Syntax Tree
	uint32_t type;

	/// The type of this abstract syntax tree when we take all of its nuances and subtleties into consideration.
	uint32_t resolvedType;

	/// The identifier of this abstract syntax tree.
	LmkString* id;

	/// The flags bound to this abstract syntax tree.
	uint32_t flags;

	/// The namespace, and class level scope of this abstract syntax tree.
	uint32_t scope;

	/// The operation performed by this abstract syntax tree.
	uint32_t op; 

	/// The directive performed with this abstract syntax tree.
	uint32_t directive;

	/// This is the number of templates inside a generic type that are not a concrete type.
	uint32_t unsatisfiedTemplates;

	/// A reference to the AST that represents the type of this one. For variable declarations, it is the class
	/// that denotes the type of the variable as was declared. For others, it is basically the type that was
	/// evaluated based on the expression.
	struct __LMK_AST* typeClass;

	/// A the children of this abstract syntax tree and it is worth noting that this is typically only useful when the abstract syntax tree
	/// is a body of code. Otherwise, it is meaningless. Therefore, for functions, classes and control structures, this is where
	/// their sub-symbols would go.
	Vec(struct __LMK_AST*)* children;

	/// This is typically where the attributes bound to any abstract syntax tree object would go. Basically, where
	/// the annotations on parameters, functions, and all that stuff would go. We use this to keep track of the 
	/// attribute injections and things like that.
	Vec(struct __LMK_AST*)* attributes;

	/// This is the left hand side of the abstract syntax tree. For control structures, the LHS is the block or
	/// single statement that makes up the entire body of code. For method declarations, the Left hand side is the
	/// parameter information of the function declaration and argument information of a function all. For a template
	/// this is actually the list of types that this template is allowed to substitute.
	struct __LMK_AST* lhs;

	/// This is the right hand side of the abstract syntax tree. For method declarations, this is the AST that
	/// represents the return type. For a template this is actually the list of types that this template is NOT 
	/// allowed to substitute.
	struct __LMK_AST* rhs;

	/// This is the context this AST belongs to. You see, this must ALWAYS be a function or namespace and it is used to know when loops
	/// are our of line. Basically, the AST one ladder up before this one.
	struct __LMK_AST* context;

	/// This is only used when the AST has generics or supports generic programming. Sigh... this is going to be a
	/// difficult road down.
	struct __LMK_AST* template;

	/// The symbols that this AST depends on in order to function normally. These are the base structures that 
	/// would pretty much behave like Rust traits or Java interfaces that represent the concept of inheritance
	/// in Landmark.
	Vec(struct __LMK_AST*)* dependencies;

	/// The raw value of this abstract syntax tree. Useful mostly for strings, and other literals because this is where
	/// we keep their true values. However, for most things else, this is where their true names are stored. True names
	/// in the sense that we mean the names after the variable has been correctly identified in its context.
	/// 
	/// This would usually look something like `landmark-test::main:i` where i was the name of some variable declared
	/// inside the package `landmark-test` and the namespace `main.lmk`
	LmkString* raw;

	/**
	 * @brief This is the index of a variable inside a given parent at any point in time.
	 */
	uint16_t index;

	/**
	 * @brief This is the number of variables in a scope at any given point in time.
	 */
	uint16_t variables;
}	LmkAst;

/**
 * @since 0.0.1
 * @brief This is used to initialize a new abstract syntax tree of a specific type.
 *
 * @param type The type of this Abstract Syntax Tree
 *
 * @return A blank ast of the specified type.
 */
LmkAst* lmk_ast_init(uint32_t type);


/**
 * @since 0.0.1
 * @brief This is used to create a deep(-ish) copy of an abstract syntax tree. It is useful typically only when
 * we are performing template substitutions. 
 */
LmkAst* lmk_ast_copy(LmkAst* this);

/**
 * @since 0.0.1
 * @brief This is used to add an AST as a child of one other.
 * 
 * @param this The AST to add this to
 * @param child The AST we want to add as a child.
 */
void lmk_ast_addChild(LmkAst* this, LmkAst* child);

/**
 * @since 0.0.1
 * @brief This is used to add an AST as a dependency of another. The dependency of an AST is something that is
 * required during runtime (and compile time) for it to be built and utilized properly.
 *
 * @param this The AST to add this to.
 * @param dependency The dependency to... inject?
 */
void lmk_ast_addDependency(LmkAst* this, LmkAst* dependency);

/**
 * @since 0.0.1
 * @brief This function is used to get a specific child from an abstract syntax tree using its identifier in the
 * scope it resides in.
 *
 * @param this The abstract syntax tree to look for the symbol inside of.
 * @param id The identifier to use as criterion for locating the child
 *
 * @return The abstract syntax tree inside of this that has id as its identifier or an undefined pointer
 * if there is none.
 */
LmkAst* lmk_ast_getSymbolById(LmkAst* this, LmkString* id);

/**
 * @since 0.0.1
 * @brief This function gets a child from an abstract syntax tree without recursing.
 */
LmkAst* lmk_ast_getChildFrom(LmkAst* this, LmkString* id);

/**
 * @since 0.0.1
 * @brief This function is used to get a specific child from an abstract syntax tree using its full alias from the
 * scope it resides in.
 *
 * @param this The abstract syntax tree to look for the symbol inside of.
 * @param alias The alias to use as criterion for locating the child
 *
 * @return The abstract syntax tree inside of this that has alias as its fully qualified name or an
 * undefined pointer if there is none.
 */
LmkAst* lmk_ast_getSymbolByAlias(LmkAst* this, LmkString* alias);

/**
 * @brief This function is used to get a child from its parent using its raw name. 
 */
LmkAst* lmk_ast_getSymbolByRaw(LmkAst* this, LmkString* raw);

/**
 * @since 0.0.1
 * @brief Prints useful information about an abstract syntax tree in the form of a string. Typically only used for
 * debugging purposes.
 * 
 * @param this The ast to print out
 * @return A string representing the useful information to note about the ast.
 */
LmkString* lmk_ast_toString(LmkAst* this);

/**
 * @since 0.0.1
 * @brief This function is used to check if an AST represents an expression that contains a unary operation.
 */
boolean lmk_ast_isUnaryOperation(LmkAst* this);

/**
 * @since 0.0.1
 * @brief This function is used to check if an AST represents an expression that contains an arithmetic operation.
 */
boolean lmk_ast_isArithmeticOperation(LmkAst* this);

/**
 * @since 0.0.1
 * @brief This function is used to check if an AST represents an expression that contains a bitwise operation.
 */
boolean lmk_ast_isBitwiseOperation(LmkAst* this);

/**
 * @since 0.0.1
 * @brief This function is used to check if an AST represents an expression that contains a logical operation.
 */
boolean lmk_ast_isLogicalOperation(LmkAst* this);

/**
 * @since 0.0.1
 * @brief This function is used to check if an AST represents an expression that contains an operation that is an
 * assignment of any kind.
 */
boolean lmk_ast_isInlineAssignment(LmkAst* this);

/**
 * @since 0.0.1
 * @brief This function is used to check if an AST represents an expression that contains an operation of 
 * any kind.
 */
boolean lmk_ast_isOperator(LmkAst* this);

/**
 * @since 0.0.1
 * @brief This function is used to check if an AST represents an expression that contains an expression that is a
 * directive of any kind.
 */
boolean lmk_ast_isDirective(LmkAst* this);
#endif
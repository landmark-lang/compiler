#ifndef LandmarkInternal_Compiler_AST
#define LandmarkInternal_Compiler_AST

#include <lmk/vector.h>
#include <lmk/types.h>

/// Any unused abstract syntax tree that neither represents a value nor operation.
#define	LmkAstType_Unused  				(0)

/// Any abstract syntax tree that represents an expressive statement. For instance, it could be:
/// `a + b`, `!a`, `a  b`, `a | b`, `a.value ** 2`, and so on. Basically it is any boolean, arithmetic, or
/// algebraic expression.
#define	LmkAstType_Expression 			(1)

/// This is any given syntax tree that represents a collection of 2 or more expressions. It can be considered
/// that this translates to 1 line of code. 
#define	LmkAstType_Statement 			(2)

/// This is a syntax tree that is a group or collection of related statements. It is usually delimited by 
/// open braces and closing braces that are outside the context of any operation. When this is the type of an
/// AST and that AST is not a function, the directive is usually used to infer more detail about the block. Meaning
/// for a for loop, this is the type of the block and the directive field would be set to for.
#define	LmkAstType_Block 				(3)

/// This is a function's declaration. It is usually in the format `function (param0: typename) {/* Body */}`.
/// Where body is a block of code. For the abstract syntax tree,the declaration and modifiers are the abstract
/// syntax tree itself, the parameters are the left hand side, and the function body is the right hand side.
/// 
/// For the parameters... the right hand side is the typename and the value of each parameter would either be
/// a Reference or VariableDeclaration
#define	LmkAstType_FunctionDeclaration  (4)

/// This is a function's call and it is what happens so that one function can run the executable body of code.
#define	LmkAstType_FunctionCall   		(5)

/// This is the type of abstract syntax tree that represents a `class` declaration and body.
#define	LmkAstType_ClassDefinition  	(6)

/// This is the type of abstract syntax tree that represents an attribute's definition and declaration. 
#define	LmkAstType_AttributeDefinition  (7)

/// This is the type of abstract syntax tree that represents a `base`'s declaration and definition.
#define	LmkAstType_BaseDefinition 		(8)

/// This is the topmost AST that contains all children ASTs for a single namespace. 
#define	LmkAstType_Namespace  			(9)

/// This starts with the `$` operator and it is usually used to start a label. A label is used to either identify a loop
/// or to mark a certain region in a function. For the latter use case, you would want to pair it up with the `jump`
/// keyword which should technically be paired with a 
#define	LmkAstType_Label 				(10)

/// This is a reference to some value that is unitarily combined with this. It starts with the `@` operation which is a funny
/// way of saying... `at there`.
#define	LmkAstType_Reference  			(11)

/// This is an AST that annotates another one. It usually starts with a `#` and the name that follows MUST be a valid `attr`.
/// Think of this kind of like how you handle the annotations you make on Landmark objects in Landmark.
#define	LmkAstType_Annotation  			(12)

/// This is an AST that is a boolean literal.
#define	LmkAstType_Boolean 				(13)

/// This is an AST that is an integer literal. In Landmark, there are only two types of integers: the `int` 64-bit and the `very_long`
/// 128-bit integer.
#define	LmkAstType_Integer 				(14)

/// This is a floating point literal.
#define	LmkAstType_Float  				(15)

/// This is a string literal.
#define	LmkAstType_String  				(16)

/// This is the null value. It is typically a value that can only be assigned to non-null types.
#define	LmkAstType_Null					(17)

/// This is an identifier for some object. Kind of.
#define	LmkAstType_Identifier  			(18)

/// This is either the implementation of a base for a class. You see, this is fair enough. It usually starts with the
/// `use` keyword and is in the general pattern `use BaseClass for SomeClass`
#define	LmkAstType_Implementation  		(19)

/// This is an AST that declares a variable. It is usually in the form `let (mut) (final) identifier ( SomeValue);`.
/// For a variable declaration, the RHS is usually equals to the value it was assigned if it was initialized. If
/// it however was not, the RHS would be none.
/// 
/// It is also worth noting that in a variable declaration, the value would be the AST that represents its data
/// type. Just so you know.
#define	LmkAstType_VariableDeclaration  (20)

/// This AST represents a script body and it is usually in the format `script("<html>|<xml>|JSON|SQL|Something else.")` and it is worth noting that
/// scripts are probably the weirdest value types we have in Landmark for a good reason though. You see, a script in rust is a certain kind of string
/// that would be pushed forward by the server when it is running a given section of code. Kind of like an... automatic response.
/// It is worth noting however that these things do not really 
#define	LmkAstType_SymbolList  			(21)

/// This is an include statement that is used to import a namespace and use it to work in Landmark.
#define	LmkAstType_AstTypeTest  		(22)

/// This is an include statement that imports only specified stuff and their dependencies to the namespace that requires them.
#define	LmkAstType_From  				(23)

/// This is a runnable's declaration.
#define	LmkAstType_RunnableDeclaration  (24)

/// This is a runnable's call.
#define	LmkAstType_RunnableCall  		(25)

/// This is the definition of a given template which should look something like `<!(T is Something)>` or `<T>`  or `<T is Something | SomethingElse>` 
#define	LmkAstType_TemplateDefinition	(26)

/// This is basically the usage of an already defined template. It usually looks something like `<int>` or `<SomeClass>`
#define	LmkAstType_TemplateUtilization  (27)

/// Basically, anything in a class body that starts with the keyword `default`.
#define	LmkAstType_Constructor 			(29)

/// This is an array literal which looks like...
/// ```lmk
/// let arr: array<int> = [1, 2, 3];
/// ```
#define	LmkAstType_ArrayLiteral			(30)

/// This is the access of a given offset inside an array this looks like
/// ```
/// arr[0]; // Should show 0
/// ```
#define	LmkAstType_ArrayAccess 			(31)

/// This is the literal of a map or a map body. This can typically be represented like a JSON object.
/// ```
/// let map  {
/// 	"key": 1 // Value.
/// };
/// ``` 
#define	LmkAstType_MapLiteral			(32)

/// This is an operation that involves the implementation of a base for a class or another base. It starts with
/// `use` and generally looks like `use (something) for (something else)`.
#define	LmkAstType_BaseImplementation  	(33)

/// This is the declaration of a tuple in Landmark.
#define	LmkAstType_TupleLiteral 		(34)

/// This is the access of a tuple offset in Landmark.
#define	LmkAstType_TupleAccess 			(35)

/// Is this the identifier for a type?
#define	LmkAstType_TypeIdentifier		(36)

/// This is an if block.
#define	LmkAstType_If  					(37)

/// This is an else block.
#define	LmkAstType_Else  				(38)

/// Now apart from the more common use case of a `when` control structure inside of a `test` block, there is a certainly peculiar use case that I find very strange.
/// You see, a when statement can abort the execution of a function at any point in time if a condition is met WITHOUT returning any value. Even if the the function
/// does not return a `null`. Interesting, right? If you mix that up with `jump` statements, and some `result_i<T is Type>` type, you have some hacky means of error
/// handling that would catch all errors in any iteration in a loop — that I would never recommend. There are a lot of better ways to handle errors that can be inferred
/// from the way Landmark does stuff. The best way to take advantage of this behaviour is to create a closure inside of a function and then put the `when` structure
/// inside the closure. This closure should assert if the result is an error and then do something when it is.  
#define	LmkAstType_When  				(39)

/// A `test` directive. This is quite the peculiar one because it actually works such that the value of the AST is the expression
/// to validate and the children are each when directive. However, there's a strange behaviour one would notice about this thing 
/// that has its origins in the way the when keyword works. You see, a test-when control structure looks like
/// 
/// ```lmk
/// include std::math::Random;
///
/// let m  Random::int(0, 20);
/// 
/// test m {
/// when  20 { // You can call a class operator.
///			println("So... a perfect score... eh? How foolishly lucky....");
/// }
///
/// when > 10 { // You can call a class operator.
/// println("Yeah, it's greater than 10");
/// }
///
/// 	when > 5 { // You can call a class operator.
///			println("So it is greater than 5?");
/// }
/// 
/// 	when isNegative { // You can call a class method here.
///			println("Absolutely impossible. The language has broken.");
/// 	}
///
/// when 0 {
/// 	println("What are the odds?");
/// }
///	
/// 	println("So it is not 20, not greater than 10, and not greater than 5 but greater than 0? Meaning it's like... somewhere in between 1 and 4, right?");
/// }
/// ```
/// 
/// You might have notices that the other branches live inside of when blocks but there is an outlier. That outlier is treated like the default branch in a 
/// switch-case control structure and the `_ >` catch all clause in a Rust pattern matching control structure. You see, the reason is obvious because it just 
/// falls through to that statement.
#define LmkAstType_Test					(40)




/// This is used to mark abstract syntax trees that should really not perform any operations in their scope or
/// cannot perform any 
#define	LmkAstOp_None 					(0)

/// This operation contains an inline assignment. If the operand is JUST this, then it is treated like it is 
/// `` operator.
#define	LmkAstOp_InlineAssign   		(1 << 28)

/// This is an addition operation...
#define	LmkAstOp_Addition  				(1)

/// This is a subtraction operation.
#define	LmkAstOp_Subtract  				(2)

/// This is a division operation.
#define	LmkAstOp_Divide  				(3)

/// This is a divider and floor operation.
#define	LmkAstOp_DivideFloor  			(4)

/// This is a multiplication operation
#define	LmkAstOp_Multiply  				(5)

/// This is a modulus operation
#define	LmkAstOp_Modulo  				(6)

/// This is a raise to power operation
#define	LmkAstOp_RaiseToPower  			(7)

/// The unary negation operation
#define	LmkAstOp_UnaryNegate  			(8)

/// Is the left hand side greater than the right hand side?
#define	LmkAstOp_Lesser					(10)

/// Is the left hand side less than or equal to the right hand side?
#define	LmkAstOp_LesserOrEqual  		(11)

/// Is the left hand side greater than the right hand side?
#define	LmkAstOp_Greater				(12)

/// Is the left hand side greater than or equal to the right hand side?
#define	LmkAstOp_GreaterOrEqual  		(13)

/// Do the two conditions at the left hand and right hand side need to be true?
#define	LmkAstOp_ConditionalAnd  		(14)

/// Does either of the two conditions on the left or right hand side need to be true?
#define	LmkAstOp_ConditionalOr  		(15)

/// Is the left hand side equivalent to the right hand side?
#define	LmkAstOp_Equals 				(16)

/// Is the left hand not equal to the right hand side?
#define	LmkAstOp_NotEquals  			(17)

/// The unary not operation
#define	LmkAstOp_Not  					(18)

/// The bitwise and operation
#define	LmkAstOp_And					(19)

/// The bitwise exclusive or operation.
#define	LmkAstOp_Xor  					(20)

/// The bitwise OR operation.
#define	LmkAstOp_Or						(21)

/// The bitwise left shift operation
#define	LmkAstOp_LeftShift  			(22)

/// The bitwise right shift operation
#define	LmkAstOp_RightShift				(23)

/// This is the `>` operation used for... a lot of things I guess in the language.
#define	LmkAstOp_FatArrow  				(25)

/// This is the `::` operator and it usually means we want to fetch something from static context.
#define	LmkAstOp_StaticReference 		(26)

/// This is the `.` operator and it usually means we want to retrieve an object field or method.
#define	LmkAstOp_ObjectReference  		(27)

/// This is the true part of ternary operation and is denoted by the `?` operation.
#define	LmkAstOp_TernaryTrue  			(28)

/// This is the false part of the ternary operation and is denoted by the ':' operator.
#define	LmkAstOp_TernaryFalse			(29)

/// This is the operator used to check if a given field or function is defined in a given object. You see, this is
/// equivalent to the JS `!` expression and is denoted be a prefixed '??'
#define	LmkAstOp_UnaryIsNull			(30)

/// This is the operator that is used to check if a given field or function is not null or it is defined in a given
/// object and this is denoted with an expression prefixed with a `?`.
#define	LmkAstOp_UnaryNotNull			(31)

/// This is the operator that is used to execute a statement or expression if a nullable object dependency are not null. It is 
/// denoted by the `?` operator after the nullable object.
#define	LmkAstOp_IfNonNull 				(32)

/// This is the operator that is used to execute a statement when and object is not null. It is denoted by an `!` after the
/// nullable object. Unlike the If-Non-Null operator, this WILL throw an error if the value is null.
#define	LmkAstOp_RequireNonNull  		(33)

/// This is the operator that is used as a shorthand for when a value is required when null. If the left hand side is null,
/// it would return the right hand side.
#define	LmkAstOp_TernaryWhenNull  		(34)

/// This is the operator used to cast an object from one type to another. It is denoted with the `as` operator.
#define	LmkAstOp_Typecast  				(35)

/// This is used to check if the value on the left hand side is and instance of the type on the right hand side.
#define	LmkAstOp_InstanceOf  			(36)

/// This is used to check if the value on the left hand side has a type that implements the type on the right hand side.
#define	LmkAstOp_Uses					(37)




/// This is local to a function or a block.
#define	LmkAstScope_Local		(1 << 1)

/// This is something that can only be used in the namespace itself. You are not allowed to touch it. 
#define	LmkAstScope_Internal 	(1 << 2)

/// This is something that is exported to the outside of the namespace. Even without manual importation.
#define	LmkAstScope_Declared 	(1 << 3)

/// This is something that can only be used and accessed inside of the `base`, `class`, or `attr` that declares
/// it. 
#define	LmkAstScope_Exclusive 	(1 << 10)

/// This is something that can only be used and accessed inside of the `base`, `class`, or `attr` that declares
/// it and any other classes, bases, or attributes that inherit from it. 
#define	LmkAstScope_Classified	(1 << 11)

/// This is something that can be used and accessed by everyone. 
#define	LmkAstScope_Public 		(1 << 12)




/// This function or object that does something particularly unsafe from an unsafe concept or such.
#define	LmkAstFlag_Unsafe  		(1 << 29)

/// This is a mutable AST in some ways.
#define	LmkAstFlag_Mutable  	(1 << 28)

/// The pointer this AST represents cannot be assigned to any other variable.
#define	LmkAstFlag_Final  		(1 << 27)

/// This is a symbol in a class that exists in static context. Meaning, it is typically the same for all instances
/// and it is bound to the class.
#define	LmkAstFlag_Static  		(1 << 26)

/// This has been locked at this point in time.
#define	LmkAstFlag_Locked  		(1 << 25)

/// This means that this implementation, class, base, function, etc is native to the virtual machine.
#define	LmkAstFlag_Native  		(1 << 24)

/// This means that this is something declared in some library that is written in another — which is 
/// more than likely — a native language. 
#define	LmkAstFlag_External  	(1 << 23)





/// No directives have been used.
#define	LmkAstDirective_None 		(0)

/// This is a statement that needs us to jump to some label and it is worth noting that this skips the execution of anything in-between them.
#define	LmkAstDirective_Jump 		(1)

/// This is a for loop directive. Which means that this is a loop body that should
/// execute while some certain iterator is still in range.
#define	LmkAstDirective_For  		(2)

/// This is a loop that, you guessed it, runs forever until it is explicitly escaped.
#define	LmkAstDirective_Forever 	(3)

/// This is used to break out of a loop. It MIGHT also have a label so we know what loop you're trying to break.
#define	LmkAstDirective_Break  		(4)

/// This is used to continue a loop. It just returns control straight to the top of a loop and it is worth noting that this skips the execution of anything after it.
#define	LmkAstDirective_Continue  	(5)

/// A `return` statement. The `value` of a return AST is the __value__ it is supposed to return. 
#define	LmkAstDirective_Return  	(7)

/// This is `test` as a directive that is used to check if the value of a given variable inherits from an error 
/// class or is an instance of an error class. 
#define	LmkAstDirective_Test		(8)


/// This is an `await` statement. This can ONLY be called from another `runnable` (an asynchronous function) and is typically used only when you wish to wait for the
/// result of a runnable call to be completed before you move forward. This typically means you just wait until the result is returned before you actually do something.
#define	LmkAstDirective_Await 		(9)

/// This is a `block` statement. You see, this is what functions call when they want to wait for a runnable to complete before they progress in execution. It is kind of
/// their own version of an `await` statement. I did not use the same name so I can paint a very clear mental image on what is really going on. It doesn't run the process
/// of another thread in the background. Nope. it's far from it. What happens is akin to giving control of the function's context to the runnable that it is blocking for.
#define	LmkAstDirective_Block 		(10)

/// This is a `defer` statement that was kind of borrowed from Golang. You see, this statement does not execute until the function that declares it has completed. However,
/// much like one would expect, it actually works both in functions and in routines. That way, the lines between asynchronous and synchronous programming are blurred even
/// more heavily in Landmark.
#define	LmkAstDirective_Defer		(11)

/// This is a `delete` directive which is used to directly delete an in-place reference of a given variable. It also calls the destructor implementation if it has any. It
/// would delete a given reference to a variable if that reference is an alias and if it a direct reference, it deletes it altogether. So... try to avoid calling this one
/// the direct reference to a variable when you desire it to be a shared resource between different runnables and/or across packages. 
#define	LmkAstDirective_Delete  	(12)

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

/// This is a `lock` directive. A lock permanently directive associates an identifier to its memory location, fixes the value of the memory location,
/// and makes it such that a variable cannot be cleaned up even when it goes out of scope. It is essentially `locked` in the state it was in.
#define	LmkAstDirective_Lock  		(17)

/// This is an `unlock` directive. It is used to open up the state of a variable which was previously locked using the `lock` keyword. This wouldn't make
/// make a variable that was not declared as `mut`able _mutable_. That would be a sham and security risk. It only works on something that was explicitly locked
/// with the `lock` keyword. 
#define	LmkAstDirective_Unlock		(18)




/// This symbol is a namespace
#define	LmkSymbolType_Namespace 	(0)

/// This symbol is a closure. Basically, a function inside a function.
#define	LmkSymbolType_Closure		(1)

/// This symbol is a class.
#define	LmkSymbolType_Class		 	(2)

/// This symbol is a method.
#define	LmkSymbolType_Method 		(3)

/// This is an attribute declaration.
#define	LmkSymbolType_Attribute	 	(4)

/// This is a base declaration.
#define	LmkSymbolType_Base		 	(5)

/// A list of symbols separated by a comma
#define	LmkSymbolType_List			(6)

/// This is a literal
#define	LmkSymbolType_Literal 	 	(7)

/// This is a variable identifier
#define	LmkSymbolType_Identifier	(8)

/// This is a mathematical expression.
#define	LmkSymbolType_Expression	(9)

/// This has nothing inside of it.
#define	LmkSymbolType_None 		 	(999)


typedef struct __LMK_AST {
	uint32_t symbolType;

	/// The exact line number that this abstract syntax tree comes from.
	size_t line;

	/// The exact column in said line that this abstract syntax tree comes from.
	size_t column;

	/// The fully qualified data type of this symbol. This should usually look something like `std::memory::arena_i`
	char* dataType;

	/// The fully qualified Landmark compliant typename of this data type. Usually something along the lines of
	/// `std::types::object_i`.
	char* typeName;

	/// The fully qualified identifier of this symbol. This usually appends the full name of the function, 
	/// namespace, class, attribute, or base it is local to, the resolved type templates, and stuff like that.
	char* alias;

	/// Does this abstract syntax tree represent a mutable symbol/object?
	boolean mutable;

	/// Was the symbol this abstract syntax tree represents imported directly? This is just asking if it was
	/// picked up using a `from "self://ya/ya" include ( YaYa, YaYaYa );` import directive.
	boolean importedDirectly;

	/// The type of this Abstract Syntax Tree
	uint32_t type;

	/// The identifier of this abstract syntax tree.
	char* id;

	/// The flags bound to this abstract syntax tree.
	uint32_t flags;

	/// The namespace, and class level scope of this abstract syntax tree.
	uint32_t scope;

	/// The operation performed by this abstract syntax tree.
	uint32_t op; 

	/// The directive performed with this abstract syntax tree.
	uint32_t directive;

	/// A reference to the AST that represents the type of this one. For variable declarations, it is the class
	/// that denotes the type of the variable as was declared. For others, it is basically the type that was
	/// evaluated based on the expression.
	struct __LMK_AST* typeClass;

	/// A the children of this abstract syntax tree and it is worth noting that this is typically only useful when the abstract syntax tree
	/// is a block of code. Otherwise, it is meaningless.
	Vec(struct __LMK_AST*)* children;

	/// This is the value of this AST. This is typically only used by unary operations, arithmetic operations, method
	/// declarations, control structures, and so on. For control structures and method declarations, this is always going
	/// to be the `parametric`. Meaning, for function declarations this is where the parameters go and for control structures
	/// this is where the conditions go.
	struct __LMK_AST* value;

	/// This is the left hand side of the abstract syntax tree. For control structures, and method declarations,
	/// the LHS is the block or single statement that makes up the entire body of code.
	struct __LMK_AST* lhs;

	/// This is the right hand side of the abstract syntax tree. For method declarations, this is the class that
	/// represents the return type.
	struct __LMK_AST* rhs;

	/// This is the context this AST belongs to. You see, this must ALWAYS be a function or namespace and it is used to know when loops
	/// are our of line. Basically, the AST one ladder up before this one.
	struct __LMK_AST* context;

	/// This is only used when the AST has generics or supports generic programming. Sigh... this is going to be a
	/// difficult road down.
	struct __LMK_AST* template;

	/// The symbols that this 
	Vec(struct __LMK_AST*) dependencies;

	/// The raw value of this abstract syntax tree. Useful mostly for strings, and other literals because this is where
	/// we keep their true values. However, for most things else, this is where their true names are stored. True names
	/// in the sense that we mean the names after the variable has been correctly identified in its context.
	/// 
	/// This would usually look something like `landmark-test::main:i` where i was the name of some variable declared
	/// inside the package `landmark-test` and the namespace `main.lmk`
	char* raw;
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
 * @brief This is used to free up the memory used by an abstract syntax tree.
 * 
 * @param this The abstract syntax tree to free up.
 */
void lmk_ast_dealloc(LmkAst* this);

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
LmkAst* lmk_ast_getSymbolById(LmkAst* this, char* id);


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
LmkAst* lmk_ast_getSymbolByAlias(LmkAst* this, char* alias);

/**
 * @since 0.0.1
 * @brief Prints useful information about an abstract syntax tree in the form of a string. Typically only used for
 * debugging purposes.
 * 
 * @param this The ast to print out
 * @return A string representing the useful information to note about the ast.
 */
char* lmk_ast_toString(LmkAst* this);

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
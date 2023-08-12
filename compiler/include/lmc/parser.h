#ifndef LandmarkInternal_Compiler_Parser
#define LandmarkInternal_Compiler_Parser

#include <lmk/types.h>

typedef enum __LMK_AstType {
	/// Any unused abstract syntax tree that neither represents a value nor operation.
	Unused = 0,

	/// Any abstract syntax tree that represents an expressive statement. For instance, it could be:
	/// `a + b`, `!a`, `a == b`, `a | b`, `a.value ** 2`, and so on. Basically it is any boolean, arithmetic, or
	/// algebraic expression.
	Expression = 1,

	/// This is any given syntax tree that represents a collection of 2 or more expressions. It can be considered
	/// that this translates to 1 line of code. 
	Statement = 2,

	/// This is a syntax tree that is a group or collection of related statements. It is usually delimited by 
	/// open braces and closing braces that are outside the context of any operation. When this is the type of an
	/// AST and that AST is not a function, the directive is usually used to infer more detail about the block. Meaning
	/// for a for loop, this is the type of the block and the directive field would be set to for.
	Block = 3,

	/// This is a function's declaration. It is usually in the format `function (param0: typename) {/* Body */}`.
	/// Where body is a block of code. For the abstract syntax tree,the declaration and modifiers are the abstract
	/// syntax tree itself, the parameters are the left hand side, and the function body is the right hand side.
	/// 
	/// For the parameters... the right hand side is the typename and the value of each parameter would either be
	/// a Reference or VariableDeclaration
	FunctionDeclaration = 4,

	/// This is a function's call and it is what happens so that one function can run the executable body of code.
	FunctionCall  = 5,

	/// This is the type of abstract syntax tree that represents a `class` declaration and body.
	ClassDefinition = 6,

	/// This is the type of abstract syntax tree that represents an attribute's definition and declaration. 
	AttributeDefinition = 7,

	/// This is the type of abstract syntax tree that represents a `base`'s declaration and definition.
	BaseDefinition = 8,

	/// This is the topmost AST that contains all children ASTs for a single namespace. 
	Namespace = 9,

	/// This starts with the `$` operator and it is usually used to start a label. A label is used to either identify a loop
	/// or to mark a certain region in a function. For the latter use case, you would want to pair it up with the `jump`
	/// keyword which should technically be paired with a 
	Label = 10,

	/// This is a reference to some value that is unitarily combined with this. It starts with the `@` operation which is a funny
	/// way of saying... `at there`.
	Reference = 11,

	/// This is an AST that annotates another one. It usually starts with a `#` and the name that follows MUST be a valid `attr`.
	/// Think of this kind of like how you handle the annotations you make on Landmark objects in Landmark.
	Annotation = 12,

	/// This is an AST that is a boolean literal.
	Boolean = 13,

	/// This is an AST that is an integer literal. In Landmark, there are only two types of integers: the `int` 64-bit and the `very_long`
	/// 128-bit integer.
	Integer = 14,

	/// This is a floating point literal.
	Float = 15,

	/// This is a string literal.
	String = 16,

	/// This is the null value. It is typically a value that can only be assigned to non-null types.
	Null = 17,

	/// This is an identifier for some object. Kind of.
	Identifier = 18,

	/// This is either the implementation of a base for a class. You see, this is fair enough. It usually starts with the
	/// `use` keyword and is in the general pattern `use BaseClass for SomeClass`
	Implementation = 19,

	/// This is an AST that declares a variable. It is usually in the form `let (mut) (final) identifier (= SomeValue);`.
	/// For a variable declaration, the RHS is usually equals to the value it was assigned if it was initialized. If
	/// it however was not, the RHS would be none.
	/// 
	/// It is also worth noting that in a variable declaration, the value would be the AST that represents its data
	/// type. Just so you know.
	VariableDeclaration = 20,

	/// This AST represents a script body and it is usually in the format `script("<html>|<xml>|JSON|SQL|Something else.")` and it is worth noting that
	/// scripts are probably the weirdest value types we have in Landmark for a good reason though. You see, a script in rust is a certain kind of string
	/// that would be pushed forward by the server when it is running a given section of code. Kind of like an... automatic response.
	/// It is worth noting however that these things do not really 
	SymbolList = 21,

	/// This is an include statement that is used to import a namespace and use it to work in Landmark.
	Include = 22,

	/// This is an include statement that imports only specified stuff and their dependencies to the namespace that requires them.
	From = 23,

	/// This is a runnable's declaration.
	RunnableDeclaration = 24,

	/// This is a runnable's call.
	RunnableCall = 25,

	/// This is the definition of a given template which should look something like `<!(T is Something)>` or `<T>`  or `<T is Something | SomethingElse>` 
	TemplateDefinition = 26,

	/// This is basically the usage of an already defined template. It usually looks something like `<int>` or `<SomeClass>`
	TemplateUtilization = 27,

	/// Basically, anything in a class body that starts with the keyword `default`.
	Constructor = 29,

	/// This is an array literal which looks like...
	/// ```lmk
	/// let arr: array<int> = [1, 2, 3];
	/// ```
	ArrayLiteral = 30,

	/// This is the access of a given offset inside an array this looks like
	/// ```
	/// arr[0]; // Should show 0
	/// ```
	ArrayAccess = 31,

	/// This is the literal of a map or a map body. This can typically be represented like a JSON object.
	/// ```
	/// let map = {
	/// 	"key": 1 // Value.
	/// };
	/// ``` 
	MapLiteral = 32,

	/// This is the access of a given object that resides inside of a field and it usually looks like 
	/// ```
	/// map["key"]; // Should show 1
	/// ```
	MapAccess = 33,

	/// This is an operation that involves the implementation of a base for a class or another base. It starts with
	/// `use` and generally looks like `use (something) for (something else)`.
	BaseImplementation = 34,

	/// This is the declaration of a tuple in Landmark.
	TupleLiteral = 35,

	/// This is the access of a tuple offset in Landmark.
	TupleAccess = 36,

	/// Is this the identifier for a type?
	TypeIdentifier = 37,

	/// This is an if block.
	If = 38,

	/// This is an else block.
	Else = 39,
}	AstType;

typedef enum __LMK_AstOperands {
	/// This is used to mark abstract syntax trees that should really not perform any operations in their scope or
	/// cannot perform any 
	None = 0,

	/// This operation contains an inline assignment. If the operand is JUST this, then it is treated like it is 
	/// `=` operator.
	InlineAssign =  1 << 28,


	/* First, the region of mathematical operations. */


	/// This is an addition operation...
	Addition = 1,

	/// This is a subtraction operation.
	Subtract = 2,

	/// This is a division operation.
	Divide = 3,

	/// This is a divider and floor operation.
	DivideFloor = 4,

	/// This is a multiplication operation
	Multiply = 5,

	/// This is a modulus operation
	Modulo = 6,

	/// This is a raise to power operation
	RaiseToPower = 7,


	/* This is the region for comparison operations */


	/// Is the left hand side greater than the right hand side?
	Lesser = 10,

	/// Is the left hand side less than or equal to the right hand side?
	LesserOrEqual = 11,

	/// Is the left hand side greater than the right hand side?
	Greater = 12,

	/// Is the left hand side greater than or equal to the right hand side?
	GreaterOrEqual = 13,

	/// Do the two conditions at the left hand and right hand side need to be true?
	ConditionalAnd = 14,

	/// Does either of the two conditions on the left or right hand side need to be true?
	ConditionalOr = 15,

	/// Is the left hand side equivalent to the right hand side?
	Equals = 16,

	/// Is the left hand not equal to the right hand side?
	NotEquals = 17,


	/* Now it is time for bitwise expressions... */

	/// The unary not operation
	Not = 18,

	/// The bitwise and operation
	And = 19,

	/// The bitwise exclusive or operation.
	Xor = 20,

	/// The bitwise OR operation.
	Or = 21,

	/// The bitwise left shift operation
	LeftShift = 22,

	/// The bitwise right shift operation
	RightShift = 23,

	/// The bitwise right shift to zero operation
	RightShiftZero = 24,


	/* Now... for derived operations.... */

	/// This is the `=>` operation used for... a lot of things I guess in the language.
	FatArrow = 25,

	/// This is the `::` operator and it usually means we want to fetch something from static context.
	StaticReference = 26,

	/// This is the `.` operator and it usually means we want to retrieve an object field or method.
	ObjectReference = 27,

	/// This is the true part of ternary operation and is denoted by the `?` operation.
	TernaryTrue = 28,

	/// This is the false part of the ternary operation and is denoted by the ':' operator.
	TernaryFalse = 29,

	/// This is the operator used to check if a given field or function is defined in a given object. You see, this is
	/// equivalent to the JS `!` expression and is denoted be a prefixed '?'
	UnaryIsNull = 30, 

	/// This is the operator that is used to check if a given field or function is not null or it is defined in a given
	/// object and this is denoted with an expression prefixed with a `??`.
	UnaryNotNull = 31, 

	/// This is the operator that is used to execute a statement or expression if a nullable object dependency are not null. It is 
	/// denoted by the `?` operator after the nullable object.
	IfNonNull = 32, 

	/// This is the operator that is used to execute a statement when and object is not null. It is denoted by an `!` after the
	/// nullable object. Unlike the If-Non-Null operator, this WILL throw an error if the value is null.
	RequireNonNull = 33,

	/// This is the operator that is used as a shorthand for when a value is required when null. If the left hand side is null,
	/// it would return the right hand side.
	TernaryWhenNull = 34,

	/// This is the operator used to cast an object from one type to another. It is denoted with the `as` operator.
	Typecast = 35,

	/// This is used to check if the value on the left hand side is and instance of the type on the right hand side.
	InstanceOf = 36,

	/// This is used to check if the value on the left hand side has a type that implements the type on the right hand side.
	Uses = 37,
}	LmkAstOperands;


typedef enum __LMK_AstScope {
	/// This is local to a function or a block.
	Local = 1,
	
	/// This is something that can only be used in the namespace itself. You are not allowed to touch it. 
	Internal = 1 << 2,

	/// This is something that is exported to the outside of the namespace. Even without manual importation.
	Declared = 1 << 3,

	/// This is something that can only be used and accessed inside of the `base`, `class`, or `attr` that declares
	/// it. 
	Exclusive = 1 << 10,

	/// This is something that can only be used and accessed inside of the `base`, `class`, or `attr` that declares
	/// it and any other classes, bases, or attributes that inherit from it. 
	Classified = 1 << 11,

	/// This is something that can be used and accessed by everyone. 
	Public = 1 << 12,
}	LmkAstScope;

typedef enum __LMK_AstFlags {
	/// This function or object can only be executed by the system. Nobody else.
	Su = 1 << 29,

	/// This is a mutable AST in some ways.
	Mutable = 1 << 28,

	/// The pointer this AST represents cannot be assigned to any other variable.
	Final = 1 << 27,

	/// This is an abstract implementation. Meaning, the functions bound to it can be dynamically
	/// bound.
	Dynamic = 1 << 26,

	/// This has been locked at this point in time.
	Locked = 1 << 25,

	/// This means that this implementation, class, base, function, etc is native to the virtual machine.
	Native = 1 << 24,

	/// This means that this is something declared in some library that is written in another — which is 
	/// more than likely — a native language. 
	External = 1 << 23,
}	LmkAstFlags;


/**
 This is the enum that contains all possible values for directives in Landmark ASTs. it is worth noting that
 if this is a conditional directive — like a for, while, or forever loop — the value of the AST is the condition
 of the directive.
 */
typedef enum __LMK_AstDirectives {
	/// No directives have been used.
	None = 0,

	/// This is a statement that needs us to jump to some label and it is worth noting that this skips the execution of anything in-between them.
	Jump = 1,

	/// This is a for loop directive. Which means that this is a loop body that should
	/// execute while some certain iterator is still in range.
	For = 2,

	/// This is a loop that, you guessed it, runs forever until it is explicitly escaped.
	Forever = 3,

	/// This is used to break out of a loop. It MIGHT also have a label so we know what loop you're trying to break.
	Break = 4,

	/// This is used to continue a loop. It just returns control straight to the top of a loop and it is worth noting that this skips the execution of anything after it.
	Continue = 5,

	/// A `while` loop
	While = 6,

	/// A `return` statement. The `value` of a return AST is the __value__ it is supposed to return. 
	Return = 7,

	/// An `if` statement. The way the if statement abstraction works is that for every if branch, the right hand side is the
	/// `else` expression.
	If = 8,

	/// An `else` statement. The way the else statement works is that it must be the right hand side of an if expression otherwise, it
	/// shall not be parsed. We panic and scream for error.
	Else = 9,

	/// A `test` directive. This is quite the peculiar one because it actually works such that the value of the AST is the expression
	/// to validate and the children are each when directive. However, there's a strange behaviour one would notice about this thing 
	/// that has its origins in the way the when keyword works. You see, a test-when control structure looks like
	/// 
	/// ```lmk
	/// include std::math::Random;
	///
	/// let m = Random::int(0, 20);
	/// 
	/// test m {
	///     when == 20 { // You can call a class operator.
	///			println("So... a perfect score... eh? How foolishly lucky....");
	///     }
	///
	///     when > 10 { // You can call a class operator.
	///         println("Yeah, it's greater than 10");
	///     }
	///
	/// 	when > 5 { // You can call a class operator.
	///			println("So it is greater than 5?");
	///     }
	/// 
	/// 	when isNegative { // You can call a class method here.
	///			println("Absolutely impossible. The language has broken.");
	/// 	}    
	///
	///     when 0 {
	///     	println("What are the odds?");
	///     }
	///	
	/// 	println("So it is not 20, not greater than 10, and not greater than 5 but greater than 0? Meaning it's like... somewhere in between 1 and 4, right?");
	/// }
	/// ```
	/// 
	/// You might have notices that the other branches live inside of when blocks but there is an outlier. That outlier is treated like the default branch in a 
	/// switch-case control structure and the `_ =>` catch all clause in a Rust pattern matching control structure. You see, the reason is obvious because it just 
	/// falls through to that statement.
	Test = 10,

	/// Now apart from the more common use case of a `when` control structure inside of a `test` block, there is a certainly peculiar use case that I find very strange.
	/// You see, a when statement can abort the execution of a function at any point in time if a condition is met WITHOUT returning any value. Even if the the function
	/// does not return a `null`. Interesting, right? If you mix that up with `jump` statements, and some `result_i<T is Type>` type, you have some hacky means of error
	/// handling that would catch all errors in any iteration in a loop — that I would never recommend. There are a lot of better ways to handle errors that can be inferred
	/// from the way Landmark does stuff. The best way to take advantage of this behaviour is to create a closure inside of a function and then put the `when` structure
	/// inside the closure. This closure should assert if the result is an error and then do something when it is. 
	When = 11,

	/// This is an `await` statement. This can ONLY be called from another `runnable` (an asynchronous function) and is typically used only when you wish to wait for the
	/// result of a runnable call to be completed before you move forward. This typically means you just wait until the result is returned before you actually do something.
	Await = 12,

	/// This is a `block` statement. You see, this is what functions call when they want to wait for a runnable to complete before they progress in execution. It is kind of
	/// their own version of an `await` statement. I did not use the same name so I can paint a very clear mental image on what is really going on. It doesn't run the process
	/// of another thread in the background. Nope. it's far from it. What happens is akin to giving control of the function's context to the runnable that it is blocking for.
	Block = 13,

	/// This is a `defer` statement that was kind of borrowed from Golang. You see, this statement does not execute until the function that declares it has completed. However,
	/// much like one would expect, it actually works both in functions and in routines. That way, the lines between asynchronous and synchronous programming are blurred even
	/// more heavily in Landmark.
	Defer = 14,

	/// This is a `delete` directive which is used to directly delete an in-place reference of a given variable. It also calls the destructor implementation if it has any. It
	/// would delete a given reference to a variable if that reference is an alias and if it a direct reference, it deletes it altogether. So... try to avoid calling this one
	/// the direct reference to a variable when you desire it to be a shared resource between different runnables and/or across packages. 
	Delete = 15,

	/// This is the `update` directive and it is used to change the memory location that a given identifier is associated with. This should NEVER be used on a variable that has
	/// been initialized if the value it was initialized has not been destroyed using some other alias. The correct way to use this is to create an alias to hand out to other
	/// threads or packages that want to use a public variable.
	///
	/// ```lmk
	/// internal final
	/// let _instance = LibraryModule();
	///
	/// internal
	/// let instance = null;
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
	Update = 16,

	/// This is a `lock` directive. A lock permanently directive associates an identifier to its memory location, fixes the value of the memory location,
	/// and makes it such that a variable cannot be cleaned up even when it goes out of scope. It is essentially `locked` in the state it was in.
	Lock = 17,

	/// This is an `unlock` directive. It is used to open up the state of a variable which was previously locked using the `lock` keyword. This wouldn't make
	/// make a variable that was not declared as `mut`able _mutable_. That would be a sham and security risk. It only works on something that was explicitly locked
	/// with the `lock` keyword. 
	Unlock = 18,
}	LmkAstDirectives;


#endif
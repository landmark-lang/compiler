#ifndef LandmarkSources_Compiler_Lexer
#define LandmarkSources_Compiler_Lexer 1

#include <lmk/types.h>
#include <lmk/vector.h>

typedef enum __LMK_TokenType {
	// Symbolic operators
	TokenEof,

	// Mathematical operators...
	TokenPlus,
	TokenMinus,
	TokenDivide,
	TokenDivideFloor,
	TokenMultiply,
	TokenModulus,
	TokenPow,
	TokenAssignEqual,
	TokenAssignPlus,
	TokenAssignMinus,
	TokenAssignDivide,
	TokenAssignMultiply,
	TokenAssignModulus,

	/**
	 * This is the `??=` operator which is used to assign a value to a variable only if it was previously null.
	 */
	TokenAssignWhenNull,


	// Logical operators.
	TokenLesser,
	TokenGreater,
	TokenLesserOrEqual,
	TokenGreaterOrEqual, // Lexed
	TokenLogicalEquals,
	TokenLogicalNot, 
	TokenLogicalAnd,
	TokenLogicalOr,



	// Bitwise operators...
	TokenNot, // !
	TokenBitwiseAnd, // &
	TokenBitwiseOr,  // |
	TokenBitwiseXor, // ^
	TokenBitwiseLShift, // <<
	TokenBitwiseRShift, // >>



	// Delimiting operators.
	TokenLParen,
	TokenRParen,
	TokenLBrace,
	TokenRBrace,
	TokenLbracket,
	TokenRbracket,



	// Symbol-type operators.
	TokenComma,

	/// Looks like `=>` 
	TokenArrow,
	TokenSemicolon,
	TokenColon,

	/// Looks like `::`
	TokenStaticReference,

	/// Looks like `$`
	TokenLabel,

	/// Looks like `.`	
	TokenDotClass,
	
	///	Looks like `@`
	TokenReference,

	/// This is the annotation type in Landmark.
	/// `#` Starts with a hashtag.
	TokenAnnotation,

	/// This looks like `?`
	TokenQuestionMark,

	/// This looks like `??`
	TokenWhenNull,
 


	// Now for text type tokens...
	/// This means that it is a text string that might consist of underscores and numbers
	/// as well.
	TokenIdentifier, // Implementation declared

	/// This is the `use` keyword and it is pretty much identical to the `impl` keyword in rust. This is the source
	///  of all our inheritance in Landmark.
	TokenUse, // Implementation declared

	/// This is the `jump` keyword.
	TokenJump, //

	/// This is the `in` keyword.
	TokenIn, //

	/// This is the `let` keyword which is used to initialize variables.
	TokenLet, // Implementation declared

	/// This is the `function` keyword that is used to describe an executable body of code in Landmark.
	TokenFunction, // Implementation declared

	/// This is the `from` keyword which is used to add specifity to import statements. The syntax is generally
	/// ```lmk
	/// from "(std://|self://|lib://)/path/to/dependency" include (
	/// 	Something,
	/// 	SomethingElse,
	/// 	TheLastThing
	/// );
	/// ```
	TokenFrom, // Implementation declared

	/// This is the `type` keyword that is kind of treated like the base class of any and every type in Landmark.
	TokenTypename,

	/// This is an identifier type token that represents a primitive type in Landmark.
	TokenPrimitiveType,

	/// This is the `is` keyword which  is used to investigate if a value is descended from a given parent.
	TokenInstanceOf,

	/// This is the `uses` keyword which is used to check if a given variable's type implements some other type.
	TokenUses,

	/// This is the `include` keyword
	TokenInclude, // Implementation declared,

	/// This is the `as` keyword used for typecasting and modular imports.
	TokenAs,

	/// This is the `inject` keyword and it is used for adding fields or functions to an object outside of the 
	/// schema described by its parent `class` or `base`. This directive keyword was made to make attributes
	/// more meaningful which is why you can't inject into an `attr` and only really a `class` or `base`.
	TokenInject,

	/// This is the `__lmk_native` keyword which makes the compiler understand that the entity that is beind described
	/// is something native to the virtual meaning. Meaning, it is not defined in the standard library and the standard
	/// library only provides an abstraction of sorts.
	TokenNative,

	/// This is the `external` keyword which is used to tell the compiler that this object, or function is declared in
	/// some script written in another language which is typically a native one.
	TokenExternal,

	/// This is the `unsafe` keyword and it marks code that is very much... unsafe or cannot be executed without being
	/// scheduled by the Landmark interpreter.
	TokenUnsafe,

	/// This is the `for` keyword that is used for iterating in an iterator. The body of the for statement defines
	TokenFor,

	/// This is the `forever` keyword
	TokenForever,

	/// This is the `break` keyword which is used to leave the context of execution of a given loop and enter its parent
	TokenBreak,

	/// This is the `forever` keyword
	TokenContinue,

	/// This is the `while` keyword
	TokenWhile,

	/// This is the `return` keyword used to indicate the return value of a function. 
	TokenReturn,

	/// This is the `if` keyword
	TokenIf,

	/// This is the `else` keyword
	TokenElse,

	/// This is the `test` keyword which is used to terminate the entire program if the value of a variable is either
	/// an extension of the 'error_i' class, is undefined, or it is false.
	TokenTest,

	/// This is the `when` keyword which is used to do something little and end a function when a condition is met.
	/// Of course, without returning any values.
	TokenWhen,

	/// This is the `await` keyword
	TokenAwait,

	/// This is the `block` keyword which makes a synchronous function wait until an asynchronous one completes
	/// before moving forward.
	TokenBlock,

	/// This is the `defer` keyword which we might not need but we reserve it nonotheless.
	TokenDefer,

	/// This is the `runnable` keyword which is pretty much equivalent to async in any other
	/// language.
	TokenRunnable,

	/// This is the `mut` keyword. This is to tell the compiler and runtime that the value of
	/// this variable CAN change.
	TokenMutable,

	/// This is the `final` keyword which is used to tell the compiler that a given memory location cannot
	/// be associated with any other variable but this one.
	TokenFinal,

	/// This is the `delete` keyword used to deallocate all memory used by a variable. It is
	/// an asynchronous operation which does not block the execution of other tasks.
	TokenDelete,

	/// This is the `update` keyword and it is used to change the memory location a given identifier points to.
	/// This is typically only useful when you want to hide something or create someting new called the concept
	/// of aliases. Where, you can have two variables that point to the same exact spot in memory. It is kind of
	/// like pointing by value. However, one interesting part is that if one of the different aliases is locked, it
	/// does not necessarily mean that all of them have to be locked. 😉 You can actually lock the address you use
	/// to reference the variable on your own and create another variable to access the value that would be treated
	/// as a kind of read-only alias.
	/// 
	/// Meaning, internally, you not only have a pointer that can perform legitimate CRUD on a variable but also 
	/// have a referece that has ONLY read access to the value of the said variable.
	TokenUpdate,

	/// This is the `to` keyword that is only found in the scope of a correlating update keyword. You see, this is
	/// typically useful only when there is a corresponding `update` keyword in the range.
	TokenTo,

	/// This is the `lock` keyword which is used to tell the compiler and runtime that a
	/// given variable should NOW be treated like its constant. Only the same thread that
	/// locked a variable can unlock it. Any variable that is locked cannot be cleaned up even when
	/// it goes __out of scope__. It is up to *you* the programmer to remember to `unlock` all things
	/// that you `lock`.
	/// 
	/// Hence locking a variable does two things:
	/// - persists the variable and gives it an infinite lifetime.
	/// - protects the variable from write access on other threads or packes than the one that created it.
	/// - permanently associates the identifier to the memory location at the time of the lock(its value).
	/// 
	/// In the future, I'd probably expand this so that you could even choose the threads that can write the
	/// locked values inside of a program scope.
	TokenLock,

	/// This is the `unlock` keyword which is used to tell the compiler and runtime that a given variable that
	///  was locked can now be open for use. 
	TokenUnlock,

	/// This is a class declaration using the `class` keyword.
	TokenClass,

	/// This is a the method in a class that represents its default value. It is worth noting that this can also
	/// be a single assignment.
	TokenDefault,

	/// This is a the keyword used when a class method or field should exist at the static scope.
	TokenStatic,

	/// This is an attribute declaration using the `attr` keyword. Attributes in Landmark
	/// are like annotations in any other language that features them.  
	TokenAttribute,

	/// This is exactly like a Rust trait. A `base` is a kind of special class that can be
	/// implemented and it  is the only way we have inheritance in Landmark. Landmark does not
	/// feature extensions. 
	TokenBase,

	/// This is a modifier for a `class` method that means that each object might implement it
	/// differently.
	TokenDynamic,

	/// This is a reference to the current instance of a class.
	TokenThis,

	/// This is the `self` keyword and a reference to the current class itself.
	TokenSelf,

	/// This is the `super` keyword and a reference to the object but from the context of the
	/// `base` that it is implementing. 
	TokenSuper,

	/// This is the `that` keyword and a reference to the `base` a class is overriding.
	/// attribute that it is implementing.
	TokenThat,

	/// This is either `__declared`, or `internal`
	TokenScopeNamespace,

	/// This is a class level scope like `public`, `classified`, or `exclusive`. The `public` modifier means that 
	/// that field or class method is accessible from anywhere within the program's code. The `classified` modifier
	/// means that the field or class method can only be accessed inside of the class that owns it. It is the highest
	/// level of protection any class object or method has in Landmark. The `exclusive` modifier, you probably guessed
	/// it, is middle ground between the `public` and `exclusive` scopes. You see, this particular modifier means that
	/// the field or class method is only accessible WHEN you use the base. That means that a only `base`s can
	/// contain fields and methods that are modified as `exclusive`.
	TokenScopeClass,

	// Now for value literals...
	TokenLiteralBoolean,
	TokenLiteralNull,
	TokenLiteralInt,
	TokenLiteralFloat,
	TokenLiteralString,
}	TokenType;


typedef struct __LMK_Token {
	TokenType type;
	char* value;
	size_t line;
	size_t column;
}	LmkToken;

/**
 * @since 0.0.1
 * @brief This is a function used to initialize a Landmark token which takes its type, column, and line into
 * account.
 *
 * @param type 
 * @return LmkToken* 
 */
LmkToken* lmk_token_init(TokenType type, size_t line, size_t column, char* value);


LmkVector* lmk_lexer_tokenize(char* path);
#endif // !LandmarkSources_Compiler_Lexer
use std::{fs::File, io::BufReader};

pub enum TokenType {
	// Symbolic operators
	TokenEof,
	TokenDoc,



	// Mathematical operators...
	TokenPlus,
	TokenMinus,
	TokenDivide,
	TokenMultiply,
	TokenModulus,
	TokenPow,
	TokenDecrement,
	TokenIncrement,
	TokenAssignEqual,
	TokenAssignPlus,
	TokenAssignMinus,
	TokenAssignDivide,
	TokenAssignMultiply,
	TokenAssignModulus,
	TokenAssignPow,
	TokenAssignOr,
	TokenNegate,


	// Logical operators.
	TokenLesser,
	TokenGreater,
	TokenLesserOrEqual,
	TokenGreaterOrEqual, //Lexed
	TokenLogicalEquals,
	TokenLogicalNot,
	TokenLogicalAnd,
	TokenLogicalOr,



	// Bitwise operators...
	TokenBitwiseNot,
	TokenBitwiseAnd,
	TokenBitwiseOr,
	TokenBitwiseXor,
	TokenBitwiseOc,
	TokenBitwiseTc,
	TokenBitwiseLshift,
	TokenBitwiseRshift,



	// Delimiting operators.
	TokenLparen,
	TokenRparen,
	TokenLbrace,
	TokenRbrace,
	TokenLbracket,
	TokenRbracket,



	// Symbol-type operators.
	TokenComma,

	/// Looks like `=>` 
	TokenArrow,
	TokenSemicolon,
	TokenColon,

	/// Looks like `::`
	TokenStaticReferece,

	/// Looks like `$`
	TokenLabel,

	/// Looks like `.`	
	TokenObjectReference,
	
	///	Looks like `@`
	TokenAnnotation,

	/// This looks like `?`
	TokenQuestionMark,

	/// This looks like `??`
	TokenWhenNull,
	


	// Now for text type tokens...
	/// This means that it is a text string that might consist of underscores and numbers
	/// as well.
	TokenIdentifier,

	/// This is the `with` keyword
	TokenWith,

	/// This is the `jump` keyword.
	TokenJump,

	/// This is the `in` keyword.
	TokenIn,

	/// This is the `from` keyword
	TokenFrom,

	/// This is the `include` keyword
	TokenInclude,

	/// This is the `for` keyword
	TokenFor,

	/// This is the `forever` keyword
	TokenForever,

	/// This is the `while` keyword
	TokenWhile,

	/// This is the `if` keyword
	TokenIf,

	/// This is the `else` keyword
	TokenElse,

	/// This is the `test` keyword
	TokenTest,

	/// This is the `when` keyword
	TokenWhen,

	/// This is the `using` keyword
	TokenUsing,

	/// This is the `await` keyword
	TokenAwait,

	/// This is the `runnable` keyword which is pretty much equivalent to async in any other
	/// language.
	TokenRunnable,

	/// This is the `mut` keyword. This is to tell the compiler and runtime that the value of
	/// this variable CAN change.
	TokenMutable,

	/// This is the `final` keyword which is used to tell the compiler that a given cannot
	/// be associated with any other variable but this one.
	TokenFinal,

	/// This is the `delete` keyword used to deallocate all memory used by a variable. It is
	/// an asynchronous operation which does not block the execution of other tasks.
	TokenDelete,

	/// This is the `inject` keyword and it is used to place a field or function inside of
	/// an object when it is not specified by the class that it implements.
	TokenInject,

	/// This is the `lock` keyword which is used to tell the compiler and runtime that a
	/// given variable should NOW be treated like its constant. Only the same thread that
	/// locked a variable can unlock it.
	TokenLock,

	/// This is the `unlock` keyword which is used to tell the compiler and runtime that a
	/// given variable that was locked can now be open for use.
	TokenUnlock,

	/// This is a class declaration using the `class` keyword.
	TokenClass,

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

	/// This is a class level scope like `public`, `classified`, or `exclusive`
	TokenScopeClass,

	// Now for value literals...
	TokenLiteralBoolean,
	TokenLiteralNull,
	TokenLiteralInt,
	TokenLiteralFloat,
	TokenLiteralString,
}

pub struct Token {
	token_type: TokenType,
	value: String,
	line: i32,
	column: i32,
}

pub struct Lexer {
	tokens: Vec<Token>,
	line: i32,
	column: i32,
}

impl From<File> for Lexer {
    fn from(value: File) -> Self {
        let mut tokens = Vec::<Token>::new();
		let reader = BufReader::new(value);
		let mut line = 1i32;
		let mut column = 1i32;

		// Now, we populate this lexer with tokens...


		return Lexer {
			tokens,
			line,
			column,
		};
    }
}
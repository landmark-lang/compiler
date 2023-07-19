use std::{fs::File, io::{BufReader, Result, BufRead, Error, ErrorKind}};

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

pub fn tokenize_stream(value: File) -> Result<Lexer> {
	let mut tokens = Vec::<Token>::new();
	let mut reader = BufReader::new(value);
	let mut line = 1i32;
	let mut column = 1i32;

	// This is our buffer.
	let mut buffer = Vec::<u8>::new();
	let mut c: char;

	// Are we in a comment block?
	let mut in_comment_block: bool = false; 

	// Now, we populate this lexer with tokens...
	while reader.read_until(b'\n', &mut buffer).expect("read_until failed") != 0 {
        // this moves the ownership of the read data to s
        // there is no allocation
        let s = String::from_utf8(buffer.clone()).expect("from_utf8 failed");
        let arr: Vec<char> = s.chars().collect();
		let mut i = 0;
		let size = arr.len();

		// If we are in a comment block...
		if in_comment_block {
			c = arr[i];

			while i < size {
				column += 1;
				i += 1;

				// If we have already reached the end of our spans...
				if i >= size {
					break; // We leave this to the next line.
				}

				// If we found the closing tag...
				if c == '*' && arr[i] == '/' {
					i += 1; // Move out of the comment block.
					in_comment_block = false;
					break;
				}

				c = arr[i];
				continue;
			}

			// Increase the line count by 1.
			line += 1;
			column = 0;

			// If we are still in a comment block, to the next line we go.
			if in_comment_block {
				continue; // Move to the next line in this file...
			}
		}

		while i < size {
			// First, we check to see the current character.
			c = arr[i];

			// First, we try to digest comments...
			if c == '/' {
				let next = if i < size - 2 { arr[i + 1] } else { '\0' };

				// If this is a line comment...
				if next == '/' {
					// Since we are eating this line by line... we can also just do this
					while i < size {
						column += 1;
						i += 1;
						continue;
					}

					line += 1;
					column = 1;
				}

				else if next == '*' {
					// Advance i two times to enter the first thing inside the comment
					i += 2;
					in_comment_block = true;
				}

				else {
					tokens.push(Token {
						token_type: TokenType::TokenColon,
						value: String::from(':'),
						line,
						column
					})
				}
			}

			// Now we try to parse static contexts and stuff like that.
			else if c == ':' {

			}

			else if c.is_alphabetic() || c == '_' {

			}

			else if c.is_whitespace() {
				if c == '\n' {
					line += 1;
					column = 1;
				}

				else {
					column += 1;
				}
			}

			else {
				println!("❌  Unexpected character {} on line {} ", c.to_string(), line);
				std::process::exit(1);
			}

 			// Increment this.
			i += 1;
		}

        // this returns the ownership of the read data to buf
        // there is no allocation
        buffer = s.into_bytes();
        buffer.clear();
    }

	return Ok(Lexer {
		tokens,
		line,
		column,
	});
}

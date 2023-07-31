use std::{fs::File, io::{BufReader, Result, BufRead}, path::PathBuf};
use regex::Regex;

use crate::util::console::{lmk_print_warning, lmk_print_error};

#[derive(Debug, PartialEq)]
pub enum TokenType {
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
	TokenGreaterOrEqual, //Lexed
	TokenLogicalEquals,
	TokenLogicalNot, 
	TokenLogicalAnd,
	TokenLogicalOr,



	// Bitwise operators...
	TokenNot, // !
	TokenBitwiseAnd, // &
	TokenBitwiseOr,  // |
	TokenBitwiseXor, // ^
	TokenBitwiseLshift, // <<
	TokenBitwiseRshift, // >>
	TokenBitwiseRshiftZero, // >>>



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
	TokenInclude, // Implementation delcared,

	/// This is the `as` keyword used for typecasting and modular imports.
	TokenAs,

	/// This is the `inject` keyword and it is used for adding fields or functions to an object outside of the 
	/// schema described by its parent `class` or `base`. This directive keyword was made to make attributes
	/// more meaningful which is why you can't inject into an `attr` and only really a `class` or `base`.
	TokenInject,

	/// This is the `__vm_native` keyword which makes the compiler understand that the entity that is beind described
	/// is something native to the virtual meaning. Meaning, it is not defined in the standard library and the standard
	/// library only provides an abstraction of sorts.
	TokenNative,

	/// This is the `external` keyword which is used to tell the compiler that this object, or function is declared in
	/// some script written in another language which is typically a native one.
	TokenExternal,

	/// This is the `su` keyword and it marks code that is very much... unsafe or cannot be executed without being
	/// scheduled by the Landmark interpreter.
	TokenSu,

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

	/// This is the `test` keyword
	TokenTest,

	/// This is the `when` keyword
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
}

pub struct Token {
	pub token_type: TokenType,
	pub value: String,
	pub line: usize,
	pub column: usize,
}

impl Token {
	pub fn to_string(&self) -> String {
		format!("<{:?} value='{}' position=#{}:{}/> ", self.token_type, self.value, self.line, self.column)
	}
} 

impl Clone for TokenType {
    fn clone(&self) -> Self {
        match self {
            Self::TokenEof => Self::TokenEof,
            Self::TokenPlus => Self::TokenPlus,
            Self::TokenMinus => Self::TokenMinus,
            Self::TokenDivide => Self::TokenDivide,
            Self::TokenDivideFloor => Self::TokenDivideFloor,
            Self::TokenMultiply => Self::TokenMultiply,
            Self::TokenModulus => Self::TokenModulus,
            Self::TokenPow => Self::TokenPow,
            Self::TokenAssignEqual => Self::TokenAssignEqual,
            Self::TokenAssignPlus => Self::TokenAssignPlus,
            Self::TokenAssignMinus => Self::TokenAssignMinus,
            Self::TokenAssignDivide => Self::TokenAssignDivide,
            Self::TokenAssignMultiply => Self::TokenAssignMultiply,
            Self::TokenAssignModulus => Self::TokenAssignModulus,
            Self::TokenAssignWhenNull => Self::TokenAssignWhenNull,
            Self::TokenLesser => Self::TokenLesser,
			Self::TokenPrimitiveType => Self::TokenPrimitiveType,
            Self::TokenGreater => Self::TokenGreater,
            Self::TokenLesserOrEqual => Self::TokenLesserOrEqual,
            Self::TokenGreaterOrEqual => Self::TokenGreaterOrEqual,
            Self::TokenLogicalEquals => Self::TokenLogicalEquals,
            Self::TokenLogicalNot => Self::TokenLogicalNot,
            Self::TokenLogicalAnd => Self::TokenLogicalAnd,
            Self::TokenLogicalOr => Self::TokenLogicalOr,
            Self::TokenNot => Self::TokenNot,
            Self::TokenBitwiseAnd => Self::TokenBitwiseAnd,
            Self::TokenBitwiseOr => Self::TokenBitwiseOr,
            Self::TokenBitwiseXor => Self::TokenBitwiseXor,
            Self::TokenBitwiseLshift => Self::TokenBitwiseLshift,
            Self::TokenBitwiseRshift => Self::TokenBitwiseRshift,
            Self::TokenBitwiseRshiftZero => Self::TokenBitwiseRshiftZero,
            Self::TokenLparen => Self::TokenLparen,
            Self::TokenRparen => Self::TokenRparen,
            Self::TokenLbrace => Self::TokenLbrace,
            Self::TokenRbrace => Self::TokenRbrace,
            Self::TokenLbracket => Self::TokenLbracket,
            Self::TokenRbracket => Self::TokenRbracket,
            Self::TokenComma => Self::TokenComma,
            Self::TokenArrow => Self::TokenArrow,
            Self::TokenSemicolon => Self::TokenSemicolon,
            Self::TokenColon => Self::TokenColon,
            Self::TokenStaticReferece => Self::TokenStaticReferece,
            Self::TokenLabel => Self::TokenLabel,
            Self::TokenDotClass => Self::TokenDotClass,
            Self::TokenReference => Self::TokenReference,
            Self::TokenAnnotation => Self::TokenAnnotation,
            Self::TokenQuestionMark => Self::TokenQuestionMark,
            Self::TokenWhenNull => Self::TokenWhenNull,
            Self::TokenIdentifier => Self::TokenIdentifier,
            Self::TokenUse => Self::TokenUse,
            Self::TokenJump => Self::TokenJump,
            Self::TokenIn => Self::TokenIn,
            Self::TokenLet => Self::TokenLet,
            Self::TokenFunction => Self::TokenFunction,
            Self::TokenFrom => Self::TokenFrom,
            Self::TokenTypename => Self::TokenTypename,
            Self::TokenInstanceOf => Self::TokenInstanceOf,
            Self::TokenUses => Self::TokenUses,
            Self::TokenInclude => Self::TokenInclude,
            Self::TokenAs => Self::TokenAs,
            Self::TokenNative => Self::TokenNative,
            Self::TokenInject => Self::TokenInject,
            Self::TokenExternal => Self::TokenExternal,
            Self::TokenSu => Self::TokenSu,
            Self::TokenFor => Self::TokenFor,
            Self::TokenForever => Self::TokenForever,
            Self::TokenBreak => Self::TokenBreak,
            Self::TokenContinue => Self::TokenContinue,
            Self::TokenWhile => Self::TokenWhile,
            Self::TokenReturn => Self::TokenReturn,
            Self::TokenIf => Self::TokenIf,
            Self::TokenElse => Self::TokenElse,
            Self::TokenTest => Self::TokenTest,
            Self::TokenWhen => Self::TokenWhen,
            Self::TokenAwait => Self::TokenAwait,
            Self::TokenBlock => Self::TokenBlock,
            Self::TokenDefer => Self::TokenDefer,
            Self::TokenRunnable => Self::TokenRunnable,
            Self::TokenMutable => Self::TokenMutable,
            Self::TokenFinal => Self::TokenFinal,
            Self::TokenDelete => Self::TokenDelete,
            Self::TokenUpdate => Self::TokenUpdate,
            Self::TokenTo => Self::TokenTo,
            Self::TokenLock => Self::TokenLock,
            Self::TokenUnlock => Self::TokenUnlock,
            Self::TokenClass => Self::TokenClass,
            Self::TokenDefault => Self::TokenDefault,
            Self::TokenStatic => Self::TokenStatic,
            Self::TokenAttribute => Self::TokenAttribute,
            Self::TokenBase => Self::TokenBase,
            Self::TokenDynamic => Self::TokenDynamic,
            Self::TokenThis => Self::TokenThis,
            Self::TokenSelf => Self::TokenSelf,
            Self::TokenSuper => Self::TokenSuper,
            Self::TokenThat => Self::TokenThat,
            Self::TokenScopeNamespace => Self::TokenScopeNamespace,
            Self::TokenScopeClass => Self::TokenScopeClass,
            Self::TokenLiteralBoolean => Self::TokenLiteralBoolean,
            Self::TokenLiteralNull => Self::TokenLiteralNull,
            Self::TokenLiteralInt => Self::TokenLiteralInt,
            Self::TokenLiteralFloat => Self::TokenLiteralFloat,
            Self::TokenLiteralString => Self::TokenLiteralString,
        }
    }
}

impl Clone for Token {
    fn clone(&self) -> Self {
        Self { token_type: self.token_type.clone(), value: self.value.clone(), line: self.line.clone(), column: self.column.clone() }
    }
}

fn get_file(value: PathBuf) -> Result<File> {
	return Ok(File::open(value)?);
}

// The first pass the compiler goes through
pub fn get_file_contents(value: PathBuf) -> Vec<char> {
	// This is our buffer.
	let mut buffer = Vec::<u8>::new();
	let mut reader = BufReader::new(get_file(value).unwrap());
	let mut result = Vec::<char>::new();

	// Now, we populate this lexer with tokens...
	while reader.read_until(b'\n', &mut buffer).expect("read_until failed") != 0 {
        // this moves the ownership of the read data to s
        // there is no allocation
        let s = String::from_utf8(buffer).expect("from_utf8 failed");
		let mut buf_2: Vec<char> = s.chars().collect(); 

		// Append the buffer to the result.
		result.append(&mut buf_2);

		// This is just for renormalization.
		buffer = s.into_bytes();
		buffer.clear();
	}

	return result;
}

fn terminate_unexpected_end_of_file(file: &str, line: usize, column: usize) {	
	lmk_print_error(file, "Unexpected end of file", line, column);
}

/// This is used to compare the value of a string token to constant values to understand what
/// kind of token it actually is.
fn get_symbol_token(value: String, line: usize, column: usize) -> Token {
	let token_type;


	match value.as_str() {
		"boolean" | "int" | "long" | "very_long" | "float" | "very_precise" | "string" | "any" => {
			token_type = TokenType::TokenPrimitiveType;
		},
		
		// We first check if it is a boolean literal.
		"true"|"false" => {
			token_type = TokenType::TokenLiteralBoolean;
		},

		// Next, we check if it is a null literal.
		"null" => {
			token_type = TokenType::TokenLiteralNull;
		},

		"include" => {
			token_type = TokenType::TokenInclude;
		},

		"update" => {
			token_type = TokenType::TokenUpdate;
		},

		"to" => {
			token_type = TokenType::TokenTo;
		},

		"as" => {
			token_type = TokenType::TokenAs;
		},

		"type" => {
			token_type = TokenType::TokenTypename;
		},

		"is" => {
			token_type = TokenType::TokenInstanceOf;
		},

		"let" => {
			token_type = TokenType::TokenLet;
		},
		
		"use" => {
			token_type = TokenType::TokenUse;
		},

		"from" => {
			token_type = TokenType::TokenFrom;
		},

		"return" => {
			token_type = TokenType::TokenReturn;
		},

		"jump" => {
			token_type = TokenType::TokenJump;
		}

		"in" => {
			token_type = TokenType::TokenIn;
		},

		"__vm_native" => {
			token_type = TokenType::TokenNative;
		},

		"foreign" => {
			token_type = TokenType::TokenExternal;
		},

		"su" => {
			token_type = TokenType::TokenSu;
		},

		"for" => {
			token_type = TokenType::TokenFor;
		},

		"uses" => {
			token_type = TokenType::TokenUses;
		},

		"break" => {
			token_type = TokenType::TokenBreak;
		},

		"continue" => {
			token_type = TokenType::TokenContinue;
		},

		"forever" => {
			token_type = TokenType::TokenForever;
		},

		"while" => {
			token_type = TokenType::TokenWhile;
		},

		"if" => {
			token_type = TokenType::TokenIf;
		},

		"else" => {
			token_type = TokenType::TokenElse;
		},

		"test" => {
			token_type = TokenType::TokenTest;
		},

		"when" => {
			token_type = TokenType::TokenWhen;
		},

		"await" => {
			token_type = TokenType::TokenAwait;
		},

		"block" => {
			token_type = TokenType::TokenBlock;
		},

		"defer" => {
			token_type = TokenType::TokenDefer;
		},

		"runnable" => {
			token_type = TokenType::TokenRunnable;
		},

		"mut" => {
			token_type = TokenType::TokenMutable;
		},

		"inject" => {
			token_type = TokenType::TokenInject;
		},

		"final" => {
			token_type = TokenType::TokenFinal;
		},

		"delete" => {
			token_type = TokenType::TokenDelete;
		},

		"lock" => {
			token_type = TokenType::TokenLock;
		},

		"unlock" => {
			token_type = TokenType::TokenUnlock;
		},

		"class" => {
			token_type = TokenType::TokenClass;
		},

		"function" => {
			token_type = TokenType::TokenFunction;
		},

		"static" => {
			token_type = TokenType::TokenStatic;
		},

		"default" => {
			token_type = TokenType::TokenDefault;
		},

		"attr" => {
			token_type = TokenType::TokenAttribute;
		},

		"base" => {
			token_type = TokenType::TokenBase;
		},

		"dynamic" => {
			token_type = TokenType::TokenDynamic;
		},

		"this" => {
			token_type = TokenType::TokenThis;
		},

		"self" => {
			token_type = TokenType::TokenSelf;
		},

		"super" => {
			token_type = TokenType::TokenSuper;
		},

		"that" => {
			token_type = TokenType::TokenThat;
		},

		"__declared" | "internal" => {
			token_type = TokenType::TokenScopeNamespace;
		},

		"public" | "exclusive" | "classified" => {
			token_type = TokenType::TokenScopeClass;
		},

		_ => {
			token_type = TokenType::TokenIdentifier;
		}
	}
	
	return Token{
		token_type,
		value,
		line,
		column
	};
}

/// This function is used to convert the contents of any given Landmark file into a vector of tokens.
pub fn tokenize_stream(path: PathBuf) -> Result<Vec<Token>> {
	let mut tokens = Vec::<Token>::new();
	let mut line = 1usize;
	let mut column = 1usize;
	let mut c: char;
	let arr = get_file_contents(path.clone());
	let path = path.to_str().unwrap();

	let mut i = 0;
	let size = arr.len();

	/// Used to handle the new lines we encounter while parsing.
	fn handle_new_line(line: &mut usize, column: &mut usize) {
		*line += 1;
		*column = 1;
	}


	'mainLoop: while i < size {
		// First, we check to see the current character.
		c = arr[i];

		// First, we try to digest comments...
		if c == '/' {
			let next = if i < size - 2 { arr[i + 1] } else { '\0' };

			// If this is a line comment...
			if next == '/' {
				while i < size {
					column += 1;
					i += 1;

					if i >= size {
						terminate_unexpected_end_of_file(path, line, column);
					}

					// Since we are still in bounds... we are good.
					c = arr[i];

					if c == '\n' {
						// Continue the main loop since we want to handle this newline
						// normally.
						continue 'mainLoop;
					}
				}
			}

			else if next == '*' {
				// Advance i two times to enter the first thing inside the comment
				i += 2;

				while i < size {
					// Get the current character.
					let c = arr[i];

					if c == '\n' {
						// Handle the new line if we find one...
						handle_new_line(&mut line, &mut column);
					}

					else if c == '*' {
						let n = i + 1;

						if n >= size {
							terminate_unexpected_end_of_file(path, line, column);
						}

						if arr[n] == '/' { // If this comment has finally closed.
							i += 2; // Skip out of the comment entirely.
							column += 2;
							continue 'mainLoop; // Continue the main loop to move forward.
						}

						else {
							// If not so, just advance by one and continue the loop.
							i += 1;
							column += 1;
							continue;
						}
					}

					// Increment i once. 
					i += 1;
				}

				// If we managed to break out of this loop, we got ourselves an unexpected end of file.
				terminate_unexpected_end_of_file(path, line, column);
			}

			// If this is a divide no remainder operation...
			else if next == '~' {
				i += 2;
				column += 2;

				tokens.push(Token {
					token_type: TokenType::TokenDivideFloor,
					value: String::from('/'),
					line,
					column
				});
			}

			else if next == '=' {
				i += 2;
				column += 2;

				tokens.push(Token {
					token_type: TokenType::TokenAssignDivide,
					value: String::from("/="),
					line,
					column
				});
			}

			else {
				i += 1;
				column += 1;

				tokens.push(Token {
					token_type: TokenType::TokenDivide,
					value: String::from('/'),
					line,
					column
				});
			}

			continue 'mainLoop;
		}

		// If this is a number...
		else if c.is_ascii_digit() {
			let mut index = i; 
			let mut value: String = String::new();
			let mut c = arr[index];
			let fp = Regex::new(r"^[-+]?[0-9]*\.?[0-9]+([eE][-+]?[0-9]+)?$").unwrap();
			let int = Regex::new(r"^[\+-]?([0-9]([0-9_]*[0-9])?|0[xX][0-9a-fA-F]([0-9a-fA-F_]*[0-9a-fA-F])?|0_*[0-7]([0-7_]*[0-7])?|0[bB][01]([01_]*[01])?)[lL]?$").unwrap();

			// While this is still an ASCII digit and we are in the clear...
			while c.is_ascii_digit() || c == '_' || c == '.' || c == 'e' 
			|| c == 'E' || c == 'f' || c == 'F' || c == '-' || c == '+' {
				// Just increment the column and character.
				index += 1;
				value.push(c); // Push the character to the string.

				// If thi is not just right, we break it...
				if index >= size {
					terminate_unexpected_end_of_file(path, line, column);
				}

				// Get the current character.
				c = arr[index];
			}

			match int.find(value.as_str()) {
				Some(found_int ) => {
					let res =  found_int.end();

					i += res;
					column += res;

					// Push this token to the token stream.
					tokens.push(Token {
						token_type: TokenType::TokenLiteralInt,
						value,
						line,
						column
					});

					// Continue on ahead with the main loop since we are done with this end.
					continue 'mainLoop;
				},

				// If it is not an integer...
				None => {
					// Match it as a floating ponit literal.
					match fp.find(value.as_str()) {
						Some(found_fp ) => {
							let res =  found_fp.end();

							i += res;
							column += res;

							// Push this token to the token stream.
							tokens.push(Token {
								token_type: TokenType::TokenLiteralFloat,
								value,
								line,
								column
							});

							// Continue on ahead with the main loop since we are done with this end.
							continue 'mainLoop;		
						},

						None => {
							println!("❌  Unexpected token {}. Expected a floating point or integer literal.", value);
							std::process::exit(1);
						}
					}
				}
			}
		}

		else if c == '\'' || c == '\"' {
			// We need to remember what opened this up.
			let opener = c;
			let mut value = String::new();

			// Move away from the opener
			i += 1;
			column += 1;

			// To parse string literals...
			loop {
				if i >= size {
					terminate_unexpected_end_of_file(path, line, column);
				}

				// Eat the next character.
				let mut c = arr[i];

				// This is fair enough...
				if c == opener {
					// Stop parsing this string.
					break;
				}

				else if c == '\\' {
					let next = if i < size - 2 { arr[i + 1] } else { '\0' };

					match next {
						'n' => {
							value.push('\n');

							i += 1;
							column += 1;
						},

						'r' => {
							value.push('\r');

							i += 1;
							column += 1;
						},

						't' => {
							value.push('\t');

							i += 1;
							column += 1;
						},

						'\'' => {
							value.push('\'');

							i += 1;
							column += 1;
						},

						'\"' => {
							value.push('\"');

							i += 1;
							column += 1;
						},

						' ' | '\n' | '\t' | '\r' => {
							i += 1;
							column += 1;

							// First advance c so we can check it again
							c = arr[i];

							// While this is a whitespace character...
							while c.is_ascii_whitespace() {
								i += 1;
								column += 1;

								// If this is the end... terminate the iteration.
								if i >= size {
									terminate_unexpected_end_of_file(path, line, column);
								}

								c = arr[i];
							}

							// Add this here.
							value.push(c);
						},

						// Now it is time to parse unicode escapes.
						'u' => {
							// First, leave the entire unicode escape behind.
							i += 2;
							column += 2;

							let mut uni_str = String::new();
							c = arr[i]; // Move the cursor of characters here...

							// While this is a hexadecimal digit (it is a unicode digit)
							while c.is_ascii_hexdigit() {
								uni_str.push(c); // First, push the character to the unicode string.
								
								// Increase the column and index sha... 
								i += 1;
								column += 1;

								// If this is the end... terminate the iteration.
								if i >= size {
									terminate_unexpected_end_of_file(path, line, column);
								}

								// Update the value of the character pointer.
								c = arr[i];
							}


							// Normalize because of the overcount this might introduce.
							i -= 1;
							column -= 1;

							// Since we have finished the unicode string...
							let uni_val: u32 = u32::from_str_radix(uni_str.as_str(), 16).unwrap_or(0);
							let uni_ch = char::from_u32(uni_val);

							if uni_val == 0 {
								lmk_print_warning(path, "Unexpected unicode character", uni_str, line, column);
							}

							match uni_ch {
								Some(ch) => {
									value.push(ch);
								},

								None => {
									lmk_print_warning(path, "Unexpected unicode character", uni_val, line, column);
								}
							}
						},

						_ => {
							lmk_print_warning(path, "Unexpected escape character", next, line, column);
						}
					}
				}

				else if c.is_whitespace() {
					if opener == '\"' {
						if c == '\n' {
							i += 1; // You are still required to move forward by one character.
							handle_new_line(&mut line, &mut column);
						}

						else {
							i += 1;
							column += 1;
						}

						value.push(c);
						continue;
					}

					// While this is a whitespace character...
					while c.is_ascii_whitespace() {
						i += 1;
						column += 1;

						// If this is the end... terminate the iteration.
						if i >= size {
							terminate_unexpected_end_of_file(path, line, column);
						}

						c = arr[i]; // Do nothing with it. Just consume it.
					}

					// After the incessant looping, add a single space to the stream.
					value.push(' ');
				}

				else {
					// Add this to the string
					value.push(c);

					i += 1;
					column += 1;
				}
			}

			// This is fair.
			tokens.push(Token {
				token_type: TokenType::TokenLiteralString,
				value,
				line,
				column
			});

			// Then we can push forward with this.
			i += 1;
			column += 1;

			continue 'mainLoop;
		}

		// Now we try to parse static contexts and stuff like that.
		else if c == ':' {
			let next = if i < size - 2 { arr[i + 1] } else { '\0' };

			if next == ':' {
				tokens.push(Token {
					token_type: TokenType::TokenStaticReferece,
					value: String::from("::"),
					line,
					column
				});

				// Leave the static operator completely
				i += 2;
				column += 2;
			}

			else {
				tokens.push(Token {
					token_type: TokenType::TokenColon,
					value: String::from(':'),
					line,
					column
				});

				i += 1;
				column += 1;
			}

			// Continue on with the main loop since we are done.
			continue 'mainLoop;
		}

		// Parsing semicolons...
		else if c == ';' {
			tokens.push(Token {
				token_type: TokenType::TokenSemicolon,
				value: String::from(';'),
				line,
				column
			});

			i += 1;
			column += 1;

			// Continue on with the main loop since we are done.
			continue 'mainLoop;
		}

		else if c == '=' {
			let next = if i < size - 2 { arr[i + 1] } else { '\0' };

			if next == '=' {
				tokens.push(Token {
					token_type: TokenType::TokenLogicalEquals,
					value: String::from("=="),
					line,
					column
				});

				i += 2;
				column += 2;
			}

			else if next == '>' {
				tokens.push(Token {
					token_type: TokenType::TokenArrow,
					value: String::from("=>"),
					line,
					column
				});

				i += 2;
				column += 2;
			}

			else {
				// Then it is a simple equals to
				tokens.push(Token {
					token_type: TokenType::TokenAssignEqual,
					value: String::from('='),
					line,
					column
				});

				i += 1;
				column += 1;
			}

			continue 'mainLoop;
		}

		else if c == '$' {
			// Then it is a simple equals to
			tokens.push(Token {
				token_type: TokenType::TokenLabel,
				value: String::from('$'),
				line,
				column
			});

			i += 1;
			column += 1;

			// Continue to the main loop
			continue 'mainLoop;
		}

		else if c == ',' {
			// Then it is a simple equals to
			tokens.push(Token {
				token_type: TokenType::TokenComma,
				value: String::from(','),
				line,
				column
			});

			i += 1;
			column += 1;

			// Continue to the main loop
			continue 'mainLoop;	
		}

		else if c == '#' {
			// Then it is a simple equals to
			tokens.push(Token {
				token_type: TokenType::TokenAnnotation,
				value: String::from('#'),
				line,
				column
			});

			i += 1;
			column += 1;

			// Continue to the main loop
			continue 'mainLoop;
		}

		else if c == '@' {
			// Then it is a simple equals to
			tokens.push(Token {
				token_type: TokenType::TokenReference,
				value: String::from('@'),
				line,
				column
			});

			i += 1;
			column += 1;

			// Continue to the main loop
			continue 'mainLoop;
		}

		else if c == '.' {
			// Then it is a simple equals to
			tokens.push(Token {
				token_type: TokenType::TokenDotClass,
				value: String::from('.'),
				line,
				column
			});

			i += 1;
			column += 1;

			// Continue to the main loop
			continue 'mainLoop;
		}

		else if c == '?' {
			let mut next = if i < size - 2 { arr[i + 1] } else { '\0' };

			if next == '?' {
				i += 2;
				column += 2;

				if i >= size {
					terminate_unexpected_end_of_file(path, line, column);
				}

				// First skip past the two question marks hence the WhenNull operator.
				next = arr[i];

				// This is is an 'assign when null' operation..
				if next == '=' {
					tokens.push(Token {
						token_type: TokenType::TokenAssignWhenNull,
						value: String::from("??="),
						line,
						column
					});

					// Now you need to skip past the complete assign when null operator.
					i += 1;
					column += 1; 
				}

				else {
					tokens.push(Token {
						token_type: TokenType::TokenWhenNull,
						value: String::from("??"),
						line,
						column
					});
				}
			}

			else {
				// Then it is a simple equals to
				tokens.push(Token {
					token_type: TokenType::TokenQuestionMark,
					value: String::from('?'),
					line,
					column
				});

				i += 1;
				column += 1;
			}

			// Continue to the main loop
			continue 'mainLoop;
		}




		// Now for math operators.
		else if c == '+' {
			let next = if i < size - 2 { arr[i + 1] } else { '\0' };

			if next == '=' {
				tokens.push(Token {
					token_type: TokenType::TokenAssignPlus,
					value: String::from("+="),
					line,
					column
				});

				i += 2;
				column += 2;
			}

			else {
				tokens.push(Token {
					token_type: TokenType::TokenPlus,
					value: String::from('+'),
					line,
					column
				});

				i += 1;
				column += 1;
			}

			continue 'mainLoop;
		}

		else if c == '-' {
			let next = if i < size - 2 { arr[i + 1] } else { '\0' };

			if next == '=' {
				tokens.push(Token {
					token_type: TokenType::TokenAssignMinus,
					value: String::from("-="),
					line,
					column
				});

				i += 2;
				column += 2;
			}

			// If this is a number...
			else if next.is_ascii_digit() {
				let mut index = i; 
				let mut value: String = String::new();
				let mut c = arr[index];
				let fp = Regex::new(r"^[-+]?[0-9]*\.?[0-9]+([eE][-+]?[0-9]+)?$").unwrap();
				let int = Regex::new(r"^[\+-]?([0-9]([0-9_]*[0-9])?|0[xX][0-9a-fA-F]([0-9a-fA-F_]*[0-9a-fA-F])?|0_*[0-7]([0-7_]*[0-7])?|0[bB][01]([01_]*[01])?)[lL]?$").unwrap();

				// While this is still an ASCII digit and we are in the clear...
				while c.is_ascii_digit() || c == '_' || c == '.' || c == 'e' 
				|| c == 'E' || c == 'f' || c == 'F' || c == '-' || c == '+' {
					// Just increment the column and character.
					index += 1;
					value.push(c); // Push the character to the string.

					// If thi is not just right, we break it...
					if index >= size {
						terminate_unexpected_end_of_file(path, line, column);
					}

					// Get the current character.
					c = arr[index];
				}

				match int.find(value.as_str()) {
					Some(found_int ) => {
						let res =  found_int.end();

						i += res;
						column += res;

						// Push this token to the token stream.
						tokens.push(Token {
							token_type: TokenType::TokenLiteralInt,
							value,
							line,
							column
						});

						// Continue on ahead with the main loop since we are done with this end.
						continue 'mainLoop;
					},

					// If it is not an integer...
					None => {
						// Match it as a floating ponit literal.
						match fp.find(value.as_str()) {
							Some(found_fp ) => {
								let res =  found_fp.end();

								i += res;
								column += res;

								// Push this token to the token stream.
								tokens.push(Token {
									token_type: TokenType::TokenLiteralFloat,
									value,
									line,
									column
								});

								// Continue on ahead with the main loop since we are done with this end.
								continue 'mainLoop;		
							},

							None => {
								println!("❌  Unexpected token {}. Expected a floating point or integer literal.", value);
								std::process::exit(1);
							}
						}
					}
				}
			}

			else {
				tokens.push(Token {
					token_type: TokenType::TokenMinus,
					value: String::from('-'),
					line,
					column
				});

				i += 1;
				column += 1;
			}

			continue 'mainLoop;
		}

		else if c == '*' {
			let next = if i < size - 2 { arr[i + 1] } else { '\0' };

			if next == '=' {
				tokens.push(Token {
					token_type: TokenType::TokenAssignMultiply,
					value: String::from("*="),
					line,
					column
				});

				i += 2;
				column += 2;
			}

			else if next == '*' {
				// First, move past the entire line and column.
				i += 2;
				column += 2;

				// Add the raised to the power of something token
				tokens.push(Token {
					token_type: TokenType::TokenPow,
					value: String::from("**"),
					line,
					column
				});
			}

			else {
				tokens.push(Token {
					token_type: TokenType::TokenMultiply,
					value: String::from('*'),
					line,
					column
				});

				i += 1;
				column += 1;
			}

			continue 'mainLoop;
		}

		else if c == '%' {
			let next = if i < size - 2 { arr[i + 1] } else { '\0' };

			if next == '=' {
				tokens.push(Token {
					token_type: TokenType::TokenAssignModulus,
					value: String::from("%="),
					line,
					column
				});

				i += 2;
				column += 2;
			}

			else {
				tokens.push(Token {
					token_type: TokenType::TokenModulus,
					value: String::from('%'),
					line,
					column
				});

				i += 1;
				column += 1;
			}

			continue 'mainLoop;
		}



		// Now for our logical operators...
		else if c == '!' {
			let next = if i < size - 2 { arr[i + 1] } else { '\0' };

			if next == '=' {
				tokens.push(Token {
					token_type: TokenType::TokenLogicalNot,
					value: String::from("!="),
					line,
					column
				});

				i += 2;
				column += 2;
			}

			else  {
				tokens.push(Token {
					token_type: TokenType::TokenNot,
					value: String::from('!'),
					line,
					column
				});

				// Move the indices forward.
				i += 1;
				column += 1;
			}

			// This is fine
			continue 'mainLoop;
		}

		else if c == '^' {
			tokens.push(Token {
				token_type: TokenType::TokenBitwiseXor,
				value: String::from('^'),
				line,
				column
			});

			// Move the indices forward.
			i += 1;
			column += 1;

			// This is fine
			continue 'mainLoop;
		}

		else if c == '|' {
			let next = if i < size - 2 { arr[i + 1] } else { '\0' };

			if next == '|' {
				tokens.push(Token {
					token_type: TokenType::TokenLogicalOr,
					value: String::from("||"),
					line,
					column
				});

				// Move the indices forward.
				i += 2;
				column += 2;
			}

			else {
				tokens.push(Token {
					token_type: TokenType::TokenBitwiseOr,
					value: String::from('|'),
					line,
					column
				});

				// Move the indices forward.
				i += 1;
				column += 1;
			}

			// This is fine
			continue 'mainLoop;
		}

		else if c == '&' {
			let next = if i < size - 2 { arr[i + 1] } else { '\0' };

			if next == '&' {
				tokens.push(Token {
					token_type: TokenType::TokenLogicalAnd,
					value: String::from("&&"),
					line,
					column
				});

				// Move the indices forward.
				i += 2;
				column += 2;
			}

			else {
				tokens.push(Token {
					token_type: TokenType::TokenBitwiseAnd,
					value: String::from('&'),
					line,
					column
				});

				// Move the indices forward.
				i += 1;
				column += 1;
			}

			// This is fine
			continue 'mainLoop;
		}

		else if c == '<' {
			let next = if i < size - 2 { arr[i + 1] } else { '\0' };

			if next == '<' {
				tokens.push(Token {
					token_type: TokenType::TokenBitwiseLshift,
					value: String::from("<<"),
					line,
					column
				});

				// Move the indices forward.
				i += 2;
				column += 2;
			}

			else if next == '=' {
				tokens.push(Token {
					token_type: TokenType::TokenLesserOrEqual,
					value: String::from("<="),
					line,
					column
				});

				// Move the indices forward.
				i += 2;
				column += 2;
			}

			else {
				tokens.push(Token {
					token_type: TokenType::TokenLesser,
					value: String::from('<'),
					line,
					column
				});

				// Move the indices forward.
				i += 1;
				column += 1;
			}

			// This is fine
			continue 'mainLoop;
		}

		else if c == '>' {
			let mut next = if i < size - 2 { arr[i + 1] } else { '\0' };

			if next == '>' {
				// Move the indices forward.
				i += 2;
				column += 2;

				if i >= size {
					terminate_unexpected_end_of_file(path, line, column);
				}

				next = arr[i];

				if next == '>' {
					tokens.push(Token {
						token_type: TokenType::TokenBitwiseRshiftZero,
						value: String::from(">>>"),
						line,
						column
					});

					i += 1;
					column += 1;
				}

				else {
					tokens.push(Token {
						token_type: TokenType::TokenBitwiseRshift,
						value: String::from(">>"),
						line,
						column
					});
				}
			}

			else if next == '=' {
				tokens.push(Token {
					token_type: TokenType::TokenGreaterOrEqual,
					value: String::from(">="),
					line,
					column
				});

				// Move the indices forward.
				i += 2;
				column += 2;
			}

			else {
				tokens.push(Token {
					token_type: TokenType::TokenGreater,
					value: String::from('>'),
					line,
					column
				});

				// Move the indices forward.
				i += 1;
				column += 1;
			}

			// This is fine
			continue 'mainLoop;
		}


		// Now... for delimiters
		else if c == '(' {
			tokens.push(Token {
				token_type: TokenType::TokenLparen,
				value: String::from('('),
				line,
				column
			});

			i += 1;
			column += 1;
			

			continue 'mainLoop;
		}

		else if c == ')' {
			tokens.push(Token {
				token_type: TokenType::TokenRparen,
				value: String::from(')'),
				line,
				column
			});

			i += 1;
			column += 1;
			

			continue 'mainLoop;
		}

		else if c == '[' {
			tokens.push(Token {
				token_type: TokenType::TokenLbracket,
				value: String::from('['),
				line,
				column
			});

			i += 1;
			column += 1;
			

			continue 'mainLoop;
		}

		else if c == ']' {
			tokens.push(Token {
				token_type: TokenType::TokenRbracket,
				value: String::from(']'),
				line,
				column
			});

			i += 1;
			column += 1;
			

			continue 'mainLoop;
		}

		else if c == '{' {
			tokens.push(Token {
				token_type: TokenType::TokenLbrace,
				value: String::from('{'),
				line,
				column
			});

			i += 1;
			column += 1;
			

			continue 'mainLoop;
		}

		else if c == '}' {
			tokens.push(Token {
				token_type: TokenType::TokenRbrace,
				value: String::from('}'),
				line,
				column
			});

			i += 1;
			column += 1;
			

			continue 'mainLoop;
		}



		// If this starts an identifier.
		else if c.is_ascii_alphabetic() || c == '_' {
			let mut value = String::new();

			// Now, a valid identifier is something that starts with an alphabetic character and may contain
			// alphanumeric characters or underscores.
			while c.is_ascii_alphanumeric() || c == '_' {
				value.push(c);

				// Increase the context of this line.
				i += 1;
				column += 1;

				if i >= size {
					terminate_unexpected_end_of_file(path, line, column);
					break;
				}

				// Move the character cursor.
				c = arr[i];
			}

			// Return what we get after matching this symbol against all internal symbols. 
			tokens.push(get_symbol_token(value, line, column));

			// Continue the main loop so we can handle the next character.
			continue 'mainLoop;
		}

		else if c.is_whitespace() {
			if c == '\n' {
				handle_new_line(&mut line, &mut column);
			}

			else {
				column += 1;
			}
		}

		else {
			println!("❌  Unexpected character '{}' on line {} ", c.to_string(), line);
			std::process::exit(1);
		}

		// Something depends on this and I am honestly too lazy to try to figure out what.
		i += 1;
	}

	// After everything... insert an end of file token.
	tokens.push(Token {
		token_type: TokenType::TokenEof,
		value: String::from("EOF"),
		line,
		column
	});

	// Now... you can return the lexer.
	return Ok(tokens);
}

use std::{fs::File, io::{BufReader, Result, BufRead, Error, ErrorKind}, os::fd::AsFd, path::Path};

use regex::Regex;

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

	/// This is the `block` keyword which makes a synchronous function wait until an asynchronous one completes
	/// before moving forward.
	TokenBlock,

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

	/// The `into` keyword accompanies the inject keyword.
	TokenInto,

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
	line: usize,
	column: usize,
}

pub struct Lexer {
	stream: Vec<char>,
	tokens: Vec<Token>,
	line: usize,
	column: usize,
}

// The first pass the compiler goes through
pub fn get_file_contents(value: File) -> Vec<char> {
	// This is our buffer.
	let mut buffer = Vec::<u8>::new();
	let mut reader = BufReader::new(value);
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

fn terminate_unexpected_end_of_file(line: usize, column: usize) {	
	println!("❌  Unexpected end of file on line {} and column {}.", line, column);
	std::process::exit(1);
}

/// This is used to compare the value of a string token to constant values to understand what
/// kind of token it actually is.
fn get_symbol_token(str: String, line: usize, column: usize) -> Token {
	let mut token_type = TokenType::TokenIdentifier;
	

	return Token{
		token_type
	};
}

pub fn tokenize_stream(value: File) -> Result<Lexer> {
	let mut tokens = Vec::<Token>::new();
	let mut line = 1usize;
	let mut column = 1usize;
	let mut c: char;
	let arr = get_file_contents(value);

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
						terminate_unexpected_end_of_file(line, column);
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
							terminate_unexpected_end_of_file(line, column);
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
				terminate_unexpected_end_of_file(line, column);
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

		// If this is a number...
		else if c.is_ascii_digit() {
			let mut index = i; 
			let mut value: String = String::new();
			let mut c = arr[index];
			let fp = Regex::new(r"^[-+]?[0-9]*\.?[0-9]+([eE][-+]?[0-9]+)?$").unwrap();
			let int = Regex::new(r"").unwrap();

			// While this is still an ASCII digit and we are in the clear...
			while c.is_ascii_digit() || c == '.' || c == 'e' 
			|| c == 'E' || c == 'f' || c == 'F' || c == '-' || c == '+' {
				// Just increment the column and character.
				index += 1;
				value.push(c); // Push the character to the string.

				// If thi is not just right, we break it...
				if index >= size {
					terminate_unexpected_end_of_file(line, column);
				}

				// Get the current character.
				c = arr[index];
			}


			// TODO: First match this against an integer regular expression.
			match fp.find(value.as_str()) {
				Some(found_fp ) => {
					let res =  found_fp.end();
					println!("Where the floating point number ends is {}", column + res);
					
					i += res;
					column += res;

					// Push this token to the token stream.
					tokens.push(Token {
						token_type: TokenType::TokenLiteralFloat,
						value,
						line,
						column
					});					
				},

				None => {
					println!("❌  Unexpected token {}. Expected a floating point literal.", value);
					std::process::exit(1);
				}
			}
		}

		// Now we try to parse static contexts and stuff like that.
		else if c == ':' {

		}

		// Parsing semicolons...
		else if c == ';' {
			tokens.push(Token {
				token_type: TokenType::TokenSemicolon,
				value: String::from(';'),
				line,
				column
			});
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

				// Move the character cursor.
				c = arr[i];
			}

			// TODO: Match this against all reserved internal keywords.
			tokens.push(Token {
				token_type: TokenType::TokenIdentifier,
				value,
				line,
				column
			});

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
			println!("❌  Unexpected character {} on line {} ", c.to_string(), line);
			std::process::exit(1);
		}

		// Just to keep things going for now.
		i += 1;
	}

	return Ok(Lexer {
		stream: arr,
		tokens,
		line,
		column,
	});
}

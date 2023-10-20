#include <ctype.h>

#include <lmc/lexer.h>
#include <lmc/console.h>
#include <lmc/build.h>

#include <lmk/string.h>
#include <lmk/regex.h>
#include <lmk/alloc_tracker.h>
#include <lmk/fs.h>

#define STATE_TYPE_IDENTIFIER 		(11)
#define handle_new_line		line += 1;\
							column = 1

LmkToken* get_symbol_token(LmkString* value, size_t line, size_t column) {
	TokenType token_type;
	
	if(str_equals(value, "tuple")) {
		token_type = TokenTuple;
	}
	
	// We first check if it is a boolean literal.
	else if(str_equals_any(value, (char*[]){"true", "false"}, 2)) {
		token_type = TokenLiteralBoolean;
	}

	// Next, we check if it is a null literal.
	else if(str_equals_any(value, (char*[]){"null", "undefined"}, 2)) {
		token_type = TokenLiteralNull;
	}

	else if(str_equals(value, "import")) {
		token_type = TokenInclude;
	}

	else if(str_equals(value, "update")) {
		token_type = TokenUpdate;
	}

	else if(str_equals(value, "to")) {
		token_type = TokenTo;
	}

	else if(str_equals(value, "as")) {
		token_type = TokenAs;
	}

	else if(str_equals(value, "type")) {
		token_type = TokenTypename;
	}

	else if(str_equals(value, "is")) {
		token_type = TokenInstanceOf;
	}

	else if(str_equals(value, "let")) {
		token_type = TokenLet;
	}
	
	else if(str_equals(value, "impl")) {
		token_type = TokenImplement;
	}

	else if(str_equals(value, "from")) {
		token_type = TokenFrom;
	}

	else if(str_equals(value, "return")) {
		token_type = TokenReturn;
	}

	else if(str_equals(value, "for")) {
		token_type = TokenFor;
	}

	else if(str_equals(value, "foreign")) {
		token_type = TokenExternal;
	}

	else if(str_equals(value, "comptime")) {
		token_type = TokenDefine;
	}

	else if(str_equals(value, "bindings")) {
		token_type = TokenBindings;
	}

	else if(str_equals(value, "unsafe")) {
		token_type = TokenUnsafe;
	}

	else if(str_equals(value, "enum")) {
		token_type = TokenEnum;
	}

	else if(str_equals(value, "break")) {
		token_type = TokenBreak;
	}

	else if(str_equals(value, "continue")) {
		token_type = TokenContinue;
	}

	else if(str_equals(value, "forever")) {
		token_type = TokenForever;
	}

	else if(str_equals(value, "while")) {
		token_type = TokenWhile;
	}

	else if(str_equals(value, "if")) {
		token_type = TokenIf;
	}

	else if(str_equals(value, "else")) {
		token_type = TokenElse;
	}

	else if(str_equals(value, "match")) {
		token_type = TokenMatch;
	}

	else if(str_equals(value, "when")) {
		token_type = TokenWhen;
	}

	else if(str_equals(value, "block")) {
		token_type = TokenBlock;
	}

	else if(str_equals(value, "defer")) {
		token_type = TokenDefer;
	}

	else if(str_equals(value, "async")) {
		token_type = TokenAsync;
	}

	else if(str_equals(value, "mut")) {
		token_type = TokenMutable;
	}

	else if(str_equals(value, "final")) {
		token_type = TokenFinal;
	}

	else if(str_equals(value, "delete")) {
		token_type = TokenDelete;
	}

	else if(str_equals(value, "lock")) {
		token_type = TokenLock;
	}

	else if(str_equals(value, "unlock")) {
		token_type = TokenUnlock;
	}

	else if(str_equals(value, "class")) {
		token_type = TokenClass;
	}

	else if(str_equals(value, "fn")) {
		token_type = TokenFunction;
	}

	else if(str_equals(value, "attr")) {
		token_type = TokenAttribute;
	}

	else if(str_equals(value, "base")) {
		token_type = TokenBase;
	}

	else if(str_equals(value, "this")) {
		token_type = TokenThis;
	}

	else if(str_equals(value, "Self")) {
		token_type = TokenSelf;
	}

	else if(str_equals(value, "Base")) {
		token_type = TokenSuper;
	}

	else if(str_equals_any(value, (char*[]){"__declared", "internal"}, 2)) {
		token_type = TokenScopeNamespace;
	}

	else if(str_equals_any(value, (char*[]){"public", "exclusive" , "classified"}, 3)) {
		token_type = TokenScopeClass;
	}

	else {
		token_type = TokenIdentifier;
	}
	
	return lmk_token_init(token_type, line, column, value);
}

LmkToken *lmk_token_init(TokenType type, size_t line, size_t column, LmkString *value) {
	LmkToken* token = lmk_alloc_alloc(__arena, sizeof(LmkToken));
	token->column = column;
	token->line = line;
	token->type = type;
	token->value = value;
	return token;
}

inline void terminate_unexpected_end_of_file(char* path, size_t line, size_t column) {
	__lmkPrintError(str_clone(path), "Unexpected end of file", line, column, true);
}

LmkVector* lmk_lexer_tokenize(LmkString* raws) {
	LmkVector* tokens = lmk_vec_init(TypePointer);
	tokens->mutable = true;
	tokens->disposableItems = true;

	// Read the contents of the file that we want to tokenize.
	char* path = lmk_str_toCString(raws);
	LmkSourceFile* sources = lmk_readSourceFile(path);
	__compiler->lines += sources->lines;
	char* arr = sources->content->raw;

	// If we could not find the file...
	if(is_undefined(arr)) {
		__lmkPrintError(str_clone(path), "Unable to read the contents of the specified Landmark source file. It more than likely does not exist or has been deleted.", 0, 0, true);
		return null;
	}

	// Okay, so... we found the file. Now, it is time to lex it.
	int line = 1;
	int column = 1;

	// This is for managing state information
	int state = 0;
	int lesser = 0; // The number of lesser-than symbols we have found.

	// This is the interesting bit.
	size_t size = strlen(arr);

	if(size < 1) {
		goto endOfSelf;
	}

	// This is fair enough.
	for(int i = 0; i < size; i++) {
		// The current character
		char c = arr[i];

		// First, we start by parsing comments
		if(c == '/') {
			// We check the next character in the stream.
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			// To parse line comments...
			if(next == '/') {
				i += 2; // Increment to go straight out of the comment head.
				column += 2;

				// while this iteration is still in bounds...
				while(i < size) {
					if(i >= size) {
						terminate_unexpected_end_of_file(path, line, column);
					}

					// Look at this particular character...
					next = arr[i];

					// If it is a newline character...
					if(next == '\n') {
						// Handle the new line escape
						handle_new_line;
						break; // Break the loop
					}

					else {
						++i; // Increment i
						++column; // Increment the column count.
					}
				}
			}

			else if(next == '*') {
				i += 2; // Increment to go straight out of the comment head.
				column += 2;

				// while this iteration is still in bounds...
				while(i < size) {
					if(i >= size) {
						terminate_unexpected_end_of_file(path, line, column);
					}

					// Look at this particular character...
					next = arr[i];

					// If it is a newline character...
					if(next == '\n') {
						// Handle the new line escape
						handle_new_line;
						++i; // Increment i to go out of this.
					}

					// If this MAY be the ending of the comment...
					else if(next == '*') {
						// Yeah, increment these ones again.
						++i;
						++column;

						// Do the usual bounds checking.
						if(i >= size) {
							terminate_unexpected_end_of_file(path, line, column); 
						}

						// The character... afterwards.
						next = arr[i];

						// If this comment has finally ended
						if(next == '/') {
							break;
						}
					}

					else {
						++i; // Increment i
						++column; // Increment the column count.
					}
				}
			}

			else if(next == '~') {
				// Then this is a floored division operator.
				lmk_vec_push(tokens, lmk_token_init(TokenDivideFloor, line, column, str_clone("/~")));
				++i;
				column += 2; // Move forward after that.
			}

			else if(next == '=') {
				// Then this is a... divide equal operator.
				lmk_vec_push(tokens, lmk_token_init(TokenAssignDivide, line, column, str_clone("/=")));
				++i;
				column += 2;
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenDivide, line, column++, str_clone("/")));
			}
		}

		// Next, we parse numeric literals
		else if(isdigit(c)) {
			int index = i;
			LmkString* value = lmk_str_init(null, true);

			// While this is a character that can stay inside of a floating point number or an integer...
			while(isxdigit(c) || c == '_' || c == '.' || c  == '-' || c == '+' || c == 'x' || c == 'X') {
				lmk_str_push_char(value, c);

				// Increment the index by 1.
				++index;
				++column;

				if(index >= size) {
					terminate_unexpected_end_of_file(path, line, column);
				}

				// This is fair.
				c = arr[index];
			}

			// Increase i by all of this and just throw away enough 
			i = index - 1;
			++column;

			// First, we test this as an integer.
			if(lmk_regex_match("^[\\+-]?([0-9]([0-9_]*[0-9])?|0[xX][0-9a-fA-F]([0-9a-fA-F_]*[0-9a-fA-F])?|0_*[0-7]([0-7_]*[0-7])?|0[bB][01]([01_]*[01])?)?$", lmk_str_toCString(value))) {
				if(lmk_str_startsWith(value, str_clone("0b"))) {
					lmk_table_insert(__compiler->symbolTable, lmk_str_cloneString(value), TypeInt, (LmkMapValue){ .as_int = strtoll(value->raw, null, 2) });
				}

				else {
					lmk_table_insert(__compiler->symbolTable, lmk_str_cloneString(value), TypeInt, (LmkMapValue){ .as_int = strtoll(value->raw, null, 0) });
				}

				lmk_vec_push(tokens, lmk_token_init(TokenLiteralInt, line, column - value->length, value));
			}

			else if(lmk_regex_match("^[-+]?[0-9]*\\.?[0-9]+([eE][-+]?[0-9]+)?$", lmk_str_toCString(value))) {
				lmk_table_insert(__compiler->symbolTable, lmk_str_cloneString(value), TypeFloat, (LmkMapValue){ .as_double = strtold(value->raw, null) });
				lmk_vec_push(tokens, lmk_token_init(TokenLiteralFloat, line, column - value->length, value));
			}

			else {
				char str[1024];
				sprintf(str, "Unexpected token '%s'. Expected an integer or floating point literal.", lmk_str_toCString(value));
				__lmkPrintError(str_clone(path), str, line, column - value->length, true);
			}
		}

		// Next, we parse string literals
		else if(c == '\"' || c == '\'') {
			// To parse string literals...
			const char opener = c; // The opening delimiter.
			LmkString* value = lmk_str_init(null, true);

			++i;
			++column;
			
			forever {
				if(i >= size) {
					terminate_unexpected_end_of_file(path, line, column);
				}

				// Now then, get the next character in succession.
				c = arr[i];

				if(c == opener) {
					break; // Leave the loop if this is the end of it.
				}

				// However, if it is not.
				else if(c == '\\') {
					char next = i < (size - 2) ? arr[i + 1] : '\0';

					switch(next) {
						case 'n': {
							lmk_str_push_char(value, '\n');
							i += 2;
							column += 2;
						}	break;

						case 'r': {
							lmk_str_push_char(value, '\r');
							i += 2;
							column += 2;
						}	break;

						case 't': {
							lmk_str_push_char(value, '\t');
							i += 2;
							column += 2;
						}	break;

						case '\'': {
							lmk_str_push_char(value, '\'');
							i += 2;
							column += 2;
						}	break;

						case '\"': {
							lmk_str_push_char(value, '\"');
							i += 2;
							column += 2;
						}	break;

						case ' ':
						case '\n':
						case '\t':
						case '\r': {
							// Skip over everything that has to do with the whitespace escape
							i += 2;
							column += 2;

							// Just doing this to at least pass the check
							c = next;

							while(isspace(c)) {
								if(c == '\n') { // If this is a line feed...
									handle_new_line; // Make sure to handle this new line.
								}

								if(i >= size) {
									terminate_unexpected_end_of_file(path, line, column);
								}

								// Moving forward.
								c = arr[i];

								// Then we increment the indices
								++i;
								++column;
							}

							// After that, we do nothing.
						}	break;
						
						case 'u': {
							// First, leave the premises of the unicode escape declaration
							i += 2;
							column += 2;

							if(i >= size) {
								terminate_unexpected_end_of_file(path, line, column);
							}

							// We set up space for the character code
							LmkString* characterCode = lmk_str_init(null, true);
							c = arr[i];

							// While this is a hexadecimal digit...
							while(isxdigit(c)) { // We are expecting 4 hex digits.
								lmk_str_push_char(characterCode, c); // First, push this to the character code.

								// Second, we increase our focus and then validate the existence of this thing.
								++i;
								++column;

								if(i >= size) {
									terminate_unexpected_end_of_file(path, line, column);
								}

								c = arr[i];
							}

							if(characterCode->length > 6 || characterCode->length < 4) {
								if(__compiler->warningLevel > LMK_LEVEL_WARNING_NONE) {
									__lmkPrintWarning(path, "Found a malformed Unicode character literal. Unicode codepoints can only be 4 to 6 bytes in length and should be in the range U+0001 to the range U+10FFFF. Skipping.", line, column);
								}
							}

							else {
								// Now, it is time to parse this unicode string literal as a number to see what we are
								// working with.
								uint32_t foundValue = (uint32_t)strtoul(characterCode->raw, null, 16);
								
								// If this is outside the range of unicode codepoints...
								if(foundValue > 0x10FFFF) {
									__lmkPrintError(str_clone(path), "Found a bad Unicode codepoint.", line, column, true);
								}
			
								lmk_str_push_utf8(value, foundValue);
							}
						}	break;

						default: {
							if(__compiler->warningLevel > LMK_LEVEL_WARNING_NONE) {
								LmkString* warning = lmk_str_init("Unexpected escape character \'", true);
								lmk_str_push_char(warning, next != '\0' ? next : '?');
								lmk_str_push(warning, "\'. Expected `n`, `u`, `r`, `t`, `\'`, `\"`, or a whitespace character.");
								__lmkPrintWarning(path, warning->raw, line, column);
							}
						}	break;
					}
				}
		
				else if(isspace(c)) {
					if(c == '\n') {
						handle_new_line;
					}

					if(opener == '\"') {
						if(c != '\n') {
							++column;
						}

						// This gets done anyways.
						++i;

						// Push this to the string literal.
						lmk_str_push_char(value, c);

						// Continue with the loop
						continue;
					}

					// Meaning the opener was a single quote. Therefore...
					while(isspace(c)) {
						// Always increment these.
						++i;
						++column;

						if(i >= size) {
							terminate_unexpected_end_of_file(path, line, column);
						}

						c = arr[i];
					}
				}

				else {
					++i;
					++column;
					lmk_str_push_char(value, c);
				}
			}

			++column;
			lmk_table_insert(__compiler->symbolTable, lmk_str_cloneString(value), TypeString, (LmkMapValue){ .as_ref = value});
			lmk_vec_push(tokens, lmk_token_init(TokenLiteralString, line, column, value));
		}

		// Next, we parse, identifier-like symbols
		else if(isalpha(c) || c == '_') {
			LmkString* value = lmk_str_init(null, true);

			// While this is a valid identifier in Landmark.
			while(isalnum(c) || c == '_') {
				lmk_str_push_char(value, c);
				
				++i;
				++column;

				if(i >= size) {
					terminate_unexpected_end_of_file(path, line, column);
				}

				c = arr[i];
			}

			// Backtrack by 1 step so that this keeps up with the automatic increment inside the for loop
			--i;

			// Find out what exactly this is, then push it.
			lmk_vec_push(tokens, get_symbol_token(value, line, column));

			// we are currently finding type identifiers.
			state = STATE_TYPE_IDENTIFIER;
		}

		// After that, we parse whitespace.
		else if(isspace(c)) {
			if(c == '\n') {
				handle_new_line;
			}

			else if(c == '\t') {
				column += 4; // Yeah a tab is 4 spaces in Landmark indentation.
			}

			else {
				column += 1;
			}
		}

		// After that, tuple members.
		else if(c == '$') {
			LmkString* value = lmk_str_init(null, true);
			lmk_str_push_char(value, '$');

			// This is fair enough.
			c = arr[++i];

			// While this is a valid identifier in Landmark.
			while(isdigit(c)) {
				lmk_str_push_char(value, c);
				
				++i;
				++column;

				if(i >= size) {
					terminate_unexpected_end_of_file(path, line, column);
				}

				c = arr[i];
			}

			// Backtrack by 1 step so that this keeps up with the automatic increment inside the for loop
			--i;

			// Find out what exactly this is, then push it.
			lmk_vec_push(tokens, lmk_token_init(TokenIdentifier, line, column, value));

			// we are currently finding type identifiers.
			state = STATE_TYPE_IDENTIFIER;
		}

		
		// First, miscellaneous operators
		else if(c == ':') {
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			if(next == ':') {
				// Add the static reference operator to the token vector
				lmk_vec_push(tokens, lmk_token_init(TokenStaticReference, line, column, str_clone("::")));

				++i;
				column += 2;
			}

			else if(next == '=') {
				// Add the static reference operator to the token vector
				lmk_vec_push(tokens, lmk_token_init(TokenAssignConstruct, line, column, str_clone(":=")));

				++i;
				column += 2;
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenColon, line, column++, str_clone(":")));
			}
		}

		else if(c == ';') {
			// We can semantically assume these ones go back to 0 since it is a new line. 
			lesser = 0;

			// Push the semicolon
			lmk_vec_push(tokens, lmk_token_init(TokenSemicolon, line, column++, str_clone(";")));
		}

		else if(c == '=') {
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			if(next == '=') {
				lmk_vec_push(tokens, lmk_token_init(TokenLogicalEquals, line, column, str_clone("==")));

				++i;
				column += 2;
			}

			else if(next == '>') {
				lmk_vec_push(tokens, lmk_token_init(TokenArrow, line, column, str_clone("=>")));

				++i;
				column += 2;
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenAssignEqual, line, column++, str_clone("=")));
			}
		}

		else if(c == '@') {
			lmk_vec_push(tokens, lmk_token_init(TokenMove, line, column++, str_clone("$")));
		}

		else if(c == ',') {
			lmk_vec_push(tokens, lmk_token_init(TokenComma, line, column++, str_clone(",")));
		}

		else if(c == '#') {
			lmk_vec_push(tokens, lmk_token_init(TokenAnnotation, line, column++, str_clone("#")));
		}

		else if(c == '.') {
			lmk_vec_push(tokens, lmk_token_init(TokenDotClass, line, column++, str_clone(".")));
		}

		else if(c == '?') {
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			if(next == '=') {
				lmk_vec_push(tokens, lmk_token_init(TokenAssignWhenNull, line, column, str_clone("?=")));

				++i;
				column += 2; 
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenQuestionMark, line, column++, str_clone("?")));			
			}
		}


		// For the mathematical operators
		else if(c == '+') {
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			if(next == '=') {
				lmk_vec_push(tokens, lmk_token_init(TokenAssignPlus, line, column, str_clone("+=")));

				++i;
				column += 2;
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenPlus, line, column++, str_clone("+")));
			}
		}

		else if(c == '-') {
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			if(next == '=') {
				lmk_vec_push(tokens, lmk_token_init(TokenAssignMinus, line, column, str_clone("-=")));

				++i;
				column += 2;
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenMinus, line, column++, str_clone("-")));
			}
		}

		else if(c == '*') {
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			if(next == '=') {
				lmk_vec_push(tokens, lmk_token_init(TokenAssignMultiply, line, column, str_clone("*=")));

				++i;
				column += 2;
			}

			else if(next == '*') {
				lmk_vec_push(tokens, lmk_token_init(TokenPow, line, column, str_clone("**")));

				++i;
				column += 2;
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenMultiply, line, column++, str_clone("*")));
			}
		}

		else if(c == '%') {
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			if(next == '=') {
				lmk_vec_push(tokens, lmk_token_init(TokenAssignModulus, line, column, str_clone("%=")));

				++i;
				column += 2;
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenModulus, line, column++, str_clone("%")));
			}
		}


		// Now... for logical operators.
		else if(c == '!') {
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			if(next == '=') {
				lmk_vec_push(tokens, lmk_token_init(TokenLogicalNot, line, column, str_clone("!=")));

				++i;
				column += 2;
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenNot, line, column++, str_clone("!")));
			}
		}

		else if(c == '^') {
			lmk_vec_push(tokens, lmk_token_init(TokenBitwiseXor, line, column++, str_clone("^")));
		}

		else if(c == '|') {
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			if(next == '|') {
				lmk_vec_push(tokens, lmk_token_init(TokenLogicalOr, line, column, str_clone("||")));

				++i;
				column += 2;
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenBitwiseOr, line, column++, str_clone("|")));
			}
		}

		else if(c == '&') {
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			if(next == '&') {
				lmk_vec_push(tokens, lmk_token_init(TokenLogicalAnd, line, column, str_clone("&&")));

				++i;
				column += 2;
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenBitwiseAnd, line, column++, str_clone("&")));
			}
		}

		else if(c == '<') {
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			if(next == '=') {
				lmk_vec_push(tokens, lmk_token_init(TokenLesserOrEqual, line, column, str_clone("<=")));

				++i;
				column += 2;
			}

			else if(next == '<') {
				lmk_vec_push(tokens, lmk_token_init(TokenBitwiseLShift, line, column, str_clone("<<")));

				++i;
				column += 2;
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenLesser, line, column++, str_clone("<")));
				lesser++; // Increase the number of less than symbols by 1.
			}
		}

		else if(c == '>') {
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			if(next == '=') {
				lmk_vec_push(tokens, lmk_token_init(TokenGreaterOrEqual, line, column, str_clone(">=")));

				++i;
				column += 2;
			}

			else if(next == '>') {
				// If we still have more than one less than symbol to take care of...
				if(lesser-- > 0 && state == STATE_TYPE_IDENTIFIER) {
					lmk_vec_push(tokens, lmk_token_init(TokenGreater, line, column++, str_clone(">")));

					// If this has now reset...
					if(lesser == 0) {
						state = 0; // State should be reset too.
					}
				}

				else {
					lmk_vec_push(tokens, lmk_token_init(TokenBitwiseRShift, line, column, str_clone(">>")));

					++i;
					column += 2;
				}
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenGreater, line, column++, str_clone(">")));
			}
		}


		// Now... for delimiters
		else if(c == '(') {
			lmk_vec_push(tokens, lmk_token_init(TokenLParen, line, column++, str_clone("(")));
		}

		else if(c == ')') {
			lmk_vec_push(tokens, lmk_token_init(TokenRParen, line, column++, str_clone(")")));
		}

		else if(c == '[') {
			lmk_vec_push(tokens, lmk_token_init(TokenLBracket, line, column++, str_clone("[")));
		}

		else if(c == ']') {
			lmk_vec_push(tokens, lmk_token_init(TokenRBracket, line, column++, str_clone("]")));
		}

		else if(c == '{') {
			lmk_vec_push(tokens, lmk_token_init(TokenLBrace, line, column++, str_clone("{")));
		}

		else if(c == '}') {
			lmk_vec_push(tokens, lmk_token_init(TokenRBrace, line, column++, str_clone("}")));
		}

		else {
			char str[1024];
			sprintf(str, "Unexpected character '%c'", c);
			__lmkPrintError(str_clone(path), str, line, column, true);
		}
	}

	endOfSelf:
	lmk_vec_push(tokens, lmk_token_init(
		TokenEof,
		line,
		column,
		str_clone("?")
	));

	// Yeah, now this, can be deallocated.
	tokens->mutable = false; // It is no longer mutable.
	return tokens;
}
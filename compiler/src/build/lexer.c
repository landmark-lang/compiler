#include <lmc/lexer.h>
#include <lmk/string.h>
#include <lmk/regex.h>

#include <lmk/fs.h>
#include <lmk/console.h>
#include <ctype.h>

#define handle_new_line		line += 1;\
							column = 1

LmkToken* get_symbol_token(char* value, size_t line, size_t column) {
	TokenType token_type;
	
	if(str_equals_any(value, (char*[]){"boolean", "int", "long", "very_long", "float", "very_precise", "string", "any", "pointer_i", "arena_i", "array"}, 11)) {
		token_type = TokenPrimitiveType;
	}
	
	// We first check if it is a boolean literal.
	else if(str_equals_any(value, (char*[]){"true", "false"}, 2)) {
		token_type = TokenLiteralBoolean;
	}

	// Next, we check if it is a null literal.
	else if(str_equals(value, "null")) {
		token_type = TokenLiteralNull;
	}

	else if(str_equals(value, "include")) {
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
	
	else if(str_equals(value, "use")) {
		token_type = TokenUse;
	}

	else if(str_equals(value, "from")) {
		token_type = TokenFrom;
	}

	else if(str_equals(value, "return")) {
		token_type = TokenReturn;
	}

	else if(str_equals(value, "jump")) {
		token_type = TokenJump;
	}

	else if(str_equals(value, "in")) {
		token_type = TokenIn;
	}

	else if(str_equals(value, "__vm_native")) {
		token_type = TokenNative;
	}

	else if(str_equals(value, "foreign")) {
		token_type = TokenExternal;
	}

	else if(str_equals(value, "unsafe")) {
		token_type = TokenUnsafe;
	}

	else if(str_equals(value, "for")) {
		token_type = TokenFor;
	}

	else if(str_equals(value, "uses")) {
		token_type = TokenUses;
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

	else if(str_equals(value, "test")) {
		token_type = TokenTest;
	}

	else if(str_equals(value, "when")) {
		token_type = TokenWhen;
	}

	else if(str_equals(value, "await")) {
		token_type = TokenAwait;
	}

	else if(str_equals(value, "block")) {
		token_type = TokenBlock;
	}

	else if(str_equals(value, "defer")) {
		token_type = TokenDefer;
	}

	else if(str_equals(value, "runnable")) {
		token_type = TokenRunnable;
	}

	else if(str_equals(value, "mut")) {
		token_type = TokenMutable;
	}

	else if(str_equals(value, "inject")) {
		token_type = TokenInject;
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

	else if(str_equals(value, "function")) {
		token_type = TokenFunction;
	}

	else if(str_equals(value, "static")) {
		token_type = TokenStatic;
	}

	else if(str_equals(value, "default")) {
		token_type = TokenDefault;
	}

	else if(str_equals(value, "attr")) {
		token_type = TokenAttribute;
	}

	else if(str_equals(value, "base")) {
		token_type = TokenBase;
	}

	else if(str_equals(value, "dynamic")) {
		token_type = TokenDynamic;
	}

	else if(str_equals(value, "this")) {
		token_type = TokenThis;
	}

	else if(str_equals(value, "self")) {
		token_type = TokenSelf;
	}

	else if(str_equals(value, "super")) {
		token_type = TokenSuper;
	}

	else if(str_equals(value, "that")) {
		token_type = TokenThat;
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

LmkToken *lmk_token_init(TokenType type, size_t line, size_t column, char *value) {
	LmkToken* token = malloc(sizeof(LmkToken));
	token->column = column;
	token->line = line;
	token->type = type;
	token->value = str_clone(value);
	return token;
}

void terminate_unexpected_end_of_file(char* path, size_t line, size_t column) {
	__lmkPrintError(path, "Unexpected end of file", line, column, true);
}

LmkVector* lmk_lexer_tokenize(char* path) {
	LmkVector* tokens = lmk_vec_init(Pointer);
	tokens->mutable = true;
	tokens->disposableItems = true;

	// Read the contents of the file that we want to tokenize.
	char* arr = readTextFile(path);

	// If we could not find the file...
	if(is_undefined(arr)) {
		__lmkPrintError(path, "Unable to read the contents of the specified Landmark source file. It more than likely does not exist or has been deleted.", 0, 0, true);
	}

	// Okay, so... we found the file. Now, it is time to lex it.
	int line = 1;
	int column = 1;
	size_t size = strlen(arr);
	char c = 0;

	// This is the fair thing to note.
	for(int i = 0; i < size; ++i) {
		// The current character
		c = arr[i];

		// First, we start by parsing comments
		if(c == '/') {
			// We check the next character in the stream.
			char next = i < (size - 2) ? arr[i + 1] : '\0';

			// To parse line comments...
			if(next == '/') {
				i += 2; // Increment to go straight out of the comment head.
				column += 2;
				next = arr[i];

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
				next = arr[i];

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
				lmk_vec_push(tokens, lmk_token_init(TokenDivideFloor, line, column, "/~"));
				++i;
				++column; // Move forward after that.
			}

			else if(next == '=') {
				// Then this is a... divide equal operator.
				lmk_vec_push(tokens, lmk_token_init(TokenAssignDivide, line, column, "/="));
				++i;
				++column;
			}

			else {
				lmk_vec_push(tokens, lmk_token_init(TokenDivide, line, column, "/"));
			}
		}

		else if(isxdigit(c)) {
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
			if(lmk_regex_match("^[\\+-]?([0-9]([0-9_]*[0-9])?|0[xX][0-9a-fA-F]([0-9a-fA-F_]*[0-9a-fA-F])?|0_*[0-7]([0-7_]*[0-7])?|0[bB][01]([01_]*[01])?)[lL]?$", value->raw)) {
				printf("Found an integer!\n");
				lmk_vec_push(tokens, lmk_token_init(TokenLiteralInt, line, column - value->length, value->raw));
			}

			else if(lmk_regex_match("^[-+]?[0-9]*\\.?[0-9]+([eE][-+]?[0-9]+)?$", value->raw)) {
				printf("Found a floating point number!\n");
				lmk_vec_push(tokens, lmk_token_init(TokenLiteralFloat, line, column - value->length, value->raw));
			}

			else {
				char* str = calloc(72 + value->length, sizeof(char));
				sprintf(str, "Unexpected token '%s'. Expected an integer or floating point literal.", value->raw);
				__lmkPrintError(path, str, line, column - value->length, true);
			}
		}

		else if(isspace(c)) {
			if(c == '\n') {
				handle_new_line;
			}

			else {
				column += 1;
			}
		}

		else {
			char* str = calloc(27, sizeof(char));
			sprintf(str, "Unexpected character '%c'", c);
			__lmkPrintError(path, str, line, column, true);
		}
	}

	lmk_vec_push(tokens, lmk_token_init(
		TokenEof,
		line,
		column,
		"\f"
	));

	// Yeah, now this, can be deallocated.
	free(arr);
	tokens->mutable = false; // It is no longer mutable.
	return tokens;
}
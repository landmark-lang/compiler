package parser

import (
	"fmt"
	"lmc/config"
	"regexp"
	"strings"
	"unicode"
	utf8 "unicode/utf8"
)

func (lmkParser *LmkParser) retreat(cursor *int, column *int) {
	*cursor -= 1
	*column -= 1
}

func (lmkParser *LmkParser) nextTokenChar(content string, cursor *int, line *int, column *int) byte {
	*cursor += 1
	*column += 1

	if *cursor >= len(content) {
		lmkParser.terminateUnexpectedEndOfFile(*line, *column)
	}

	// Just fetch lmkParser.
	return content[*cursor]
}

func (lmkParser *LmkParser) terminateUnexpectedEndOfFile(line int, column int) {
	config.PrintCompilerError(lmkParser.File, "Unexpected end of file found while tokenizing this file", line, column)
}

func handleNewLine(line *int, column *int) {
	*line += 1
	*column = 1
}

// A utility function used to consumes block comments. This is recursive so it IS possible to consume nested comments.
func (lmkParser *LmkParser) consumeBlockComment(index *int, line *int, column *int, content string) {
	*index += 2
	*column += 2
	length := len(content)

	//? Loop forever until we find the matching closing block...
	for {
		//? If the index is beyond bounds..
		if *index >= length {
			lmkParser.terminateUnexpectedEndOfFile(*line, *column)
		}

		// Since it is not beyond bounds, retrieve the current character.
		currentChar := content[*index]

		//? If the current character is a line feed.
		if currentChar == '\n' {
			handleNewLine(line, column)
			*index += 1
		} else if currentChar == '*' {
			*index += 1
			*column += 1

			//? Check if it is out of bounds again...
			if *index >= length {
				lmkParser.terminateUnexpectedEndOfFile(*line, *column)
			}

			// Get the next thing
			currentChar = content[*index]

			//? If that next thing is the close of this block comment...
			if currentChar == '/' {
				break
			}
		} else if currentChar == '/' {
			*index += 1
			*column += 1

			//? Check if it is out of bounds again...
			if *index >= length {
				lmkParser.terminateUnexpectedEndOfFile(*line, *column)
			}

			// Get the next thing
			currentChar = content[*index]

			//? If that next thing is the close of this block comment...
			if currentChar == '*' {
				lmkParser.consumeBlockComment(index, line, column, content)
			}
		} else {
			*index += 1
			*column += 1
		}
	}
}

func isHexDigit(b byte) bool {
	return (b >= '0' && b <= '9' || b >= 'a' && b <= 'f' || b >= 'A' && b <= 'F')
}

func isAlphanumeric(b byte) bool {
	return unicode.IsLetter(rune(b)) || unicode.IsNumber(rune(b))
}

func (lmkParser *LmkParser) getSymbolToken(token string, line int, column int, start uint32, end uint32) *LmkToken {
	var tokenType LmkTokenType

	switch token {
	case "tuple":
		tokenType = TokenTuple
	case "sizeof":
		tokenType = TokenSizeOf
	case "import":
		tokenType = TokenInclude
	case "as":
		tokenType = TokenAs
	case "type":
		tokenType = TokenTypeId
	case "typename":
		tokenType = TokenTypename
	case "is":
		tokenType = TokenInstanceOf
	case "let":
		tokenType = TokenLet
	case "union":
		tokenType = TokenUnion
	case "typeof":
		tokenType = TokenTypeOf
	case "impl":
		tokenType = TokenImplement
	case "return":
		tokenType = TokenReturn
	case "for":
		tokenType = TokenFor
	case "foreign":
		tokenType = TokenExternal
	case "export":
		tokenType = TokenExport
	case "unsafe":
		tokenType = TokenUnsafe
	case "enum":
		tokenType = TokenEnum
	case "fn":
		tokenType = TokenFunction
	case "class":
		tokenType = TokenClass
	case "base":
		tokenType = TokenBase
	case "comptime":
		tokenType = TokenComptime
	case "break":
		tokenType = TokenBreak
	case "continue":
		tokenType = TokenContinue
	case "forever":
		tokenType = TokenForever
	case "while":
		tokenType = TokenWhile
	case "when":
		tokenType = TokenWhen
	case "if":
		tokenType = TokenIf
	case "else":
		tokenType = TokenElse
	case "match":
		tokenType = TokenMatch
	case "async":
		tokenType = TokenAsync
	case "defer":
		tokenType = TokenDefer
	case "ref":
		tokenType = TokenReference
	case "mut":
		tokenType = TokenMutable
	case "this":
		tokenType = TokenThis
	case "Self":
		tokenType = TokenSelf
	case "Base":
		tokenType = TokenSuper
	case "__declared", "internal":
		tokenType = TokenScopeNamespace
	case "public", "exclusive", "classified":
		tokenType = TokenScopeClass
	case "true", "false":
		tokenType = TokenLiteralBoolean
	case "null", "undefined":
		tokenType = TokenLiteralNull
	default:
		tokenType = TokenIdentifier
	}

	return CreateToken(tokenType, line, column, token, start, end)
}

func (lmkParser *LmkParser) handleCharacter(str string, index *int, line *int, column *int, isMultiline bool) string {
	var value string
	currentChar := str[*index]
	length := len(str)

	//? If this is an escape sequence
	if currentChar == '\\' {
		nextChar := byte(0)

		// If this is fair enough..
		if *index < length-2 {
			nextChar = str[*index+1]

			//? Switching the next character.
			switch nextChar {
			// If this is the end of the file...
			case 0:
				lmkParser.terminateUnexpectedEndOfFile(*line, *column)

			//? If this is a new line...
			case 'n':
				{
					value = "\\n"
					*index += 2
					*column += 2
				}

			//? If this is a carriage return...
			case 'r':
				{
					value = "\\r"
					*index += 2
					*column += 2
				}

			//? If this is an escaped vertical tab
			case 'v':
				{

					value = "\\v"
					*index += 2
					*column += 2
				}

			//? If this is a tab character...
			case 't':
				{
					value = "\\t"
					*index += 2
					*column += 2
				}

			//? If this is an escaped single quote
			case '\'':
				{
					value = "'"
					*index += 2
					*column += 2
				}

			//? If this is an escaped double quote
			case '"':
				{
					value = "\""
					*index += 2
					*column += 2
				}

			//? If this is an escaped backtick
			case '`':
				{
					value = "`"
					*index += 2
					*column += 2
				}

			//? If this is an escaped whitespace character
			case '\t', '\n', '\v', '\f', '\r', ' ', 0x85, 0xA0:
				{
					// Skip over all that has to do with the whitespace escape.
					*index += 2
					*column += 2

					// Do this to pass the first check
					currentChar = nextChar

					//? While this is still a whitespace character.
					for unicode.IsSpace(rune(currentChar)) {
						//? If we encounter a new line...
						if currentChar == '\n' {
							handleNewLine(line, column)
						}

						//? If this is out of bounds...
						if *index >= length {
							lmkParser.terminateUnexpectedEndOfFile(*line, *column)
						}

						// Move forward.
						currentChar = str[*index]

						// Then advance again.
						*index += 1
						*column += 1
					}

					// Return a single whitespace character
					value = ""
				}

			//? Now, if this is a unicode escape sequence
			case 'u':
				{
					// Skip over all that has to do with the escape sequence.
					*index += 2
					*column += 2

					//? If this is out of bounds...
					if *index >= length {
						lmkParser.terminateUnexpectedEndOfFile(*line, *column)
					}

					// The hex code representing this unicode character.
					var characterCode string
					currentChar = str[*index]

					//? While this is still a unicode character...
					for isHexDigit(currentChar) {
						// Concatenate this character to the character code.
						characterCode = characterCode + string(currentChar)

						// Move the index and column
						*index += 1
						*column += 1

						//? If this is out of bounds...
						if *index >= length {
							lmkParser.terminateUnexpectedEndOfFile(*line, *column)
						}

						// Advance the current character.
						currentChar = str[*index]
					}

					//? If this is not a valid hex code
					if (len(characterCode) > 6 || len(characterCode) < 4) &&
						config.WarningLevel < config.WarningLevelNone {
						config.PrintCompilerWarning(lmkParser.File, fmt.Sprintf("Found a malformed Unicode character literal 'U+%s'. Unicode codepoints can only be 4 to 6 bytes in length and should be in the range U+0001 to the range U+10FFFF. Skipping.", characterCode), *line, *column)
						characterCode = "0001"
					}

					// Get the decoding results.
					runeValue, _ := utf8.DecodeRuneInString(characterCode)

					//? If this is an error
					if runeValue == utf8.RuneError && config.WarningLevel < config.WarningLevelNone {
						config.PrintCompilerWarning(lmkParser.File, fmt.Sprintf("Found a malformed Unicode character literal 'U+%s'. Unicode codepoints can only be 4 to 6 bytes in length and should be in the range U+0001 to the range U+10FFFF. Skipping.", characterCode), *line, *column)
					}

					// Now we reduce value.
					value = string(runeValue)
				}

			default:
				//
				config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Unexpected escape character '%s'", string(nextChar)), *line, *column)
			}
		}
	} else if unicode.IsSpace(rune(currentChar)) {
		//* Make sure to handle new lines properly.
		if currentChar == '\n' {
			handleNewLine(line, column)
		}

		//? If this is a multiline string...
		if isMultiline {
			*index += 1

			//? If this is not a new line, move forward.
			if currentChar != '\n' {
				*column += 1
			}

			//
			if currentChar == '\n' {
				// Push this to the string literal.
				value = "\\n"
			} else if currentChar == '\r' {
				// Push this to the string literal.
				value = "\\r"
			} else if currentChar == '\t' {
				// Push this to the string literal.
				value = "\\t"
			} else if currentChar == '\f' {
				// Push this to the string literal.
				value = "\\f"
			} else if currentChar == '\b' {
				value = "\\b"
			} else if currentChar == '\v' {
				value = "\\v"
			} else {
				value = string(currentChar)
			}
		} else {
			//? While this is white space.
			if unicode.IsSpace(rune(currentChar)) {
				*index += 1
				*column += 1

				//* Handle empty space the right way.
				if currentChar == ' ' {
					value = " "
				}

				//* Make sure to handle new lines properly.
				if currentChar == '\n' {
					handleNewLine(line, column)
				}
			}
		}
	} else {
		*index += 1
		*column += 1
		value = string(currentChar)
	}

	//* Return the value at the end of the day.
	return value
}

func (lmkParser *LmkParser) tokenize(content string) {
	tokens := make([]*LmkToken, 0, 32)
	length := len(content)
	line := 1
	column := 1
	lesser := uint32(0)

	// Is the lexer currently reading type identifiers?
	readingTypeIdentifier := false

	// Let us start this way.
	for i := 0; i < length; i += 1 {
		currentChar := content[i]

		// If we found a forward slash...
		if currentChar == '/' {
			next := lmkParser.nextTokenChar(content, &i, &line, &column)

			// If we found a line comment...
			if next == '/' {
				i += 1
				column += 1

				// Loop forever.
				for {
					//? If this goes out of bounds...
					if i >= length {
						// If this comment is the only thing in the file...
						break // Leave the loop.
					}

					// This is the current character
					currentChar = content[i]

					// After getting the current character...
					if currentChar == '\n' {
						handleNewLine(&line, &column)
						break
					}

					// If we then do this.
					i += 1
					column += 1
				}
			} else if next == '*' {
				lmkParser.consumeBlockComment(&i, &line, &column, content)
			} else if next == '~' {
				start := uint32(i)
				tokens = append(tokens, CreateToken(TokenDivideFloor, line, column, "/~", start, start+1))

				// Shift the position.
				i += 1
				column += 1
			} else if next == '=' {
				start := uint32(i)
				tokens = append(tokens, CreateToken(TokenAssignDivide, line, column, "/=", start, start+1))

				// Shift the position.
				i += 1
				column += 1
			} else {
				start := uint32(i)
				tokens = append(tokens, CreateToken(TokenDivide, line, column, "/", start, start))
				lmkParser.retreat(&i, &column) // Move backward.

				// Increment the column bro
				column += 1
			}
		} else if unicode.IsDigit(rune(currentChar)) {
			index := i
			start := uint32(i)
			value := ""

			//? For each valid character in a number
			for isHexDigit(currentChar) || currentChar == '_' || currentChar == '.' || currentChar == '-' || currentChar == '+' || currentChar == 'x' || currentChar == 'X' {
				value = value + string(currentChar)

				// Increment index and column
				index += 1
				column += 1

				// Move forward in life.
				if index >= length {
					lmkParser.terminateUnexpectedEndOfFile(line, column)
				}

				// Move forward by 1
				currentChar = content[index]
			}

			// This  moves backward by 1.
			i = index - 1
			end := uint32(i)
			column += 1

			// This is fine.
			floatingPointRegex, _ := regexp.Compile(`^[-+]?[0-9]*\.?[0-9]+([eE][-+]?[0-9]+)?$`)
			integerRegex, _ := regexp.Compile(`^[\+-]?([0-9]([0-9_]*[0-9])?|0[xX][0-9a-fA-F]([0-9a-fA-F_]*[0-9a-fA-F])?|0_*[0-7]([0-7_]*[0-7])?|0[bB][01]([01_]*[01])?)?$`)

			// This is fine.
			if integerRegex.MatchString(value) {
				value = strings.ReplaceAll(value, "_", "")
				tokens = append(tokens, CreateToken(TokenLiteralInt, line, column-len(value), value, start, end))
			} else if floatingPointRegex.MatchString(value) {
				value = strings.ReplaceAll(value, "_", "")
				tokens = append(tokens, CreateToken(TokenLiteralFloat, line, column-len(value), value, start, end))
			} else {
				config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Unexpected token \"%s\". Expected an integer literal or a floating-point literal", value), line, column)
			}
		} else if currentChar == '`' || currentChar == '"' {
			// The kind of delimiter that opened this up.
			opener := currentChar
			var value string
			start := uint32(i)

			// Increment the index and the column
			i += 1
			column += 1

			//* Now iterate until we either see the end of the file or the end of this string.
			for {
				//? If this go out of bounds, throw an error
				if i >= length {
					lmkParser.terminateUnexpectedEndOfFile(line, column)
				}

				// Fetch the current char
				currentChar = content[i]

				//? If we found the end of this string, break!
				if currentChar == opener {
					break
				} else {
					value = value + lmkParser.handleCharacter(content, &i, &line, &column, opener == '`')
				}
			}

			column += 1
			end := uint32(i)

			// Append this string to the list of tokens
			tokens = append(tokens, CreateToken(TokenLiteralString, line, column-len(value), value, start, end))
		} else if currentChar == '\'' {
			// Increase positions
			start := uint32(i)
			i += 1
			column += 1

			// Get the value of this character literal.
			value := lmkParser.handleCharacter(content, &i, &line, &column, false)

			//? Get the next token...
			if content[i] != '\'' {
				config.PrintCompilerError(lmkParser.File, "This character literal is too long.", line, column)
			}

			end := uint32(i)

			// Append this to where it has to be.
			tokens = append(tokens, CreateToken(TokenLiteralCharacter, line, column, value, start, end))

			// Forward again
			column += 1
		} else if unicode.IsLetter(rune(currentChar)) || currentChar == '_' {
			var value string
			start := uint32(i)

			//? While this can be in an identifier...
			for isAlphanumeric(currentChar) || currentChar == '_' {
				value = value + string(currentChar)

				// Increment the index and column.
				i += 1
				column += 1

				// If this is out of bounds
				if i >= length {
					lmkParser.terminateUnexpectedEndOfFile(line, column)
				}

				// Move forward.
				currentChar = content[i]
			}

			//? If what comes next is a
			if content[i] == '<' {
				readingTypeIdentifier = !readingTypeIdentifier
			}

			// Move backward.
			i -= 1

			// The end.
			end := uint32(i)

			// Now we append this identifier type token. No matter what it is.
			tokens = append(tokens, lmkParser.getSymbolToken(value, line, column, start, end))
		} else if unicode.IsSpace(rune(currentChar)) {
			// Go to another line.
			if currentChar == '\n' {
				handleNewLine(&line, &column)
			} else if currentChar == '\t' {
				column += 4
			} else if currentChar == ' ' {
				column += 1
			} else if currentChar == '\r' {
				column = 1
			}
		} else if currentChar == '$' {
			start := uint32(i)
			next := lmkParser.nextTokenChar(content, &i, &line, &column)
			var value string

			//? If this is a tuple item...
			if unicode.IsDigit(rune(next)) {
				//? While this remains true.
				for unicode.IsDigit(rune(next)) {
					// Move this on top.
					value = value + string(next)

					// First, advance the index and column.
					i += 1
					column += 1

					//? If out of bounds.
					if i >= length {
						lmkParser.terminateUnexpectedEndOfFile(line, column)
					}

					// Fetch this.
					next = content[i]
				}

				// Move 1 step backward.
				i -= 1

				// This is fine.
				end := uint32(i)

				// Push the token
				tokens = append(tokens, CreateToken(TokenTupleItem, line, column, value, start, end))
			} else if unicode.IsLetter(rune(next)) || next == '_' {
				//? While this remains true.
				for isAlphanumeric(next) || next == '_' {
					// Move this on top.
					value = value + string(next)

					// First, advance the index and column.
					i += 1
					column += 1

					//? If out of bounds.
					if i >= length {
						lmkParser.terminateUnexpectedEndOfFile(line, column)
					}

					// Fetch this.
					next = content[i]
				}

				// Move 1 step backward.
				i -= 1

				// This is fine.
				end := uint32(i)

				// Push the token
				if value == "$local" || value == "$static" || value == "$object" {
					tokens = append(tokens, CreateToken(TokenLiteralLifetime, line, column, value, start, end))
				} else {
					tokens = append(tokens, CreateToken(TokenLabel, line, column, value, start, end))
				}
			} else {
				config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Unexpected token '%c'. Expecting a decimal digit for a tuple item or a valid identifier character for a label.", next), line, column)
			}
		} else if currentChar == ':' {
			start := uint32(i)
			next := lmkParser.nextTokenChar(content, &i, &line, &column)

			// Let's see... if the next is also a colon
			if next == ':' {
				tokens = append(tokens, CreateToken(TokenStaticReference, line, column, "::", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else if next == '=' {
				tokens = append(tokens, CreateToken(TokenAssignLabel, line, column, ":=", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else {
				tokens = append(tokens, CreateToken(TokenColon, line, column, ":", start, start))
				lmkParser.retreat(&i, &column)

				// Leave it at that.
				column += 1
			}
		} else if currentChar == ';' {
			tokens = append(tokens, CreateToken(TokenSemicolon, line, column, ";", uint32(i), uint32(i)))

			lesser = 0
			column += 1
		} else if currentChar == '=' {
			start := uint32(i)
			next := lmkParser.nextTokenChar(content, &i, &line, &column)

			//? If this is another equality symbol
			if next == '=' {
				tokens = append(tokens, CreateToken(TokenLogicalEquals, line, column, "==", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else if next == '>' {
				tokens = append(tokens, CreateToken(TokenArrow, line, column, "=>", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else {
				tokens = append(tokens, CreateToken(TokenAssignEqual, line, column, "=", start, start))
				lmkParser.retreat(&i, &column)

				// Just increase the column at the end of the day.
				column += 1
			}
		} else if currentChar == ',' {
			start := uint32(i)

			tokens = append(tokens, CreateToken(TokenComma, line, column, ",", start, start))

			// Increase the column by the amount of characters we consumed in extra.
			column += 1
		} else if currentChar == '#' {
			start := uint32(i)
			tokens = append(tokens, CreateToken(TokenAnnotation, line, column, "#", start, start))

			// Increase the column by the amount of characters we consumed in extra.
			column += 1
		} else if currentChar == '.' {
			start := uint32(i)
			tokens = append(tokens, CreateToken(TokenDotClass, line, column, ".", start, start))

			// Increase the column by the amount of characters we consumed in extra.
			column += 1
		} else if currentChar == '+' {
			start := uint32(i)
			next := lmkParser.nextTokenChar(content, &i, &line, &column)

			//? If the next symbol is an equality sign
			if next == '=' {
				tokens = append(tokens, CreateToken(TokenAssignPlus, line, column, "+=", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else {
				tokens = append(tokens, CreateToken(TokenPlus, line, column, "+", start, start))
				lmkParser.retreat(&i, &column)

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			}
		} else if currentChar == '-' {
			start := uint32(i)
			next := lmkParser.nextTokenChar(content, &i, &line, &column)

			//? If the next symbol is an equality sign
			if next == '=' {
				tokens = append(tokens, CreateToken(TokenAssignMinus, line, column, "-=", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else {
				tokens = append(tokens, CreateToken(TokenMinus, line, column, "-", start, start))
				lmkParser.retreat(&i, &column)

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			}
		} else if currentChar == '*' {
			start := uint32(i)
			next := lmkParser.nextTokenChar(content, &i, &line, &column)

			//? If the next symbol is an equality sign
			if next == '=' {
				tokens = append(tokens, CreateToken(TokenAssignMultiply, line, column, "*=", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else {
				tokens = append(tokens, CreateToken(TokenMultiply, line, column, "*", start, start))
				lmkParser.retreat(&i, &column)

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			}
		} else if currentChar == '%' {
			start := uint32(i)
			next := lmkParser.nextTokenChar(content, &i, &line, &column)

			//? If the next symbol is an equality sign
			if next == '=' {
				tokens = append(tokens, CreateToken(TokenAssignModulus, line, column, "%=", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else {
				tokens = append(tokens, CreateToken(TokenModulus, line, column, "%", start, start))
				lmkParser.retreat(&i, &column)

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			}
		} else if currentChar == '!' {
			start := uint32(i)
			next := lmkParser.nextTokenChar(content, &i, &line, &column)

			//? If the next symbol is an equality sign
			if next == '=' {
				tokens = append(tokens, CreateToken(TokenLogicalNot, line, column, "!=", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else {
				tokens = append(tokens, CreateToken(TokenNot, line, column, "!", start, start))
				lmkParser.retreat(&i, &column)

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			}
		} else if currentChar == '^' {
			start := uint32(i)
			tokens = append(tokens, CreateToken(TokenBitwiseXor, line, column, "^", start, start))

			// Increase the column by the amount of characters we consumed in extra.
			column += 1
		} else if currentChar == '|' {
			start := uint32(i)
			next := lmkParser.nextTokenChar(content, &i, &line, &column)

			//? If the next symbol is another pipe sign
			if next == '|' {
				tokens = append(tokens, CreateToken(TokenLogicalOr, line, column, "||", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else {
				tokens = append(tokens, CreateToken(TokenBitwiseOr, line, column, "|", start, start))
				lmkParser.retreat(&i, &column)

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			}
		} else if currentChar == '&' {
			start := uint32(i)
			next := lmkParser.nextTokenChar(content, &i, &line, &column)

			//? If the next symbol is an equality sign
			if next == '&' {
				tokens = append(tokens, CreateToken(TokenLogicalAnd, line, column, "&&", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else {
				tokens = append(tokens, CreateToken(TokenBitwiseAnd, line, column, "&", start, start))
				lmkParser.retreat(&i, &column)

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			}
		} else if currentChar == '<' {
			start := uint32(i)
			next := lmkParser.nextTokenChar(content, &i, &line, &column)

			//? If the next symbol is an equality sign
			if next == '=' {
				tokens = append(tokens, CreateToken(TokenLesserOrEqual, line, column, "<=", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else if next == '<' {
				tokens = append(tokens, CreateToken(TokenBitwiseLShift, line, column, "<<", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else {
				tokens = append(tokens, CreateToken(TokenLesser, line, column, "<", start, start))
				lmkParser.retreat(&i, &column)

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
				lesser = lesser + 1
			}
		} else if currentChar == '>' {
			start := uint32(i)
			next := lmkParser.nextTokenChar(content, &i, &line, &column)

			//? If the next symbol is an equality sign
			if next == '=' {
				tokens = append(tokens, CreateToken(TokenGreaterOrEqual, line, column, ">=", start, start+1))

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
			} else if next == '>' {
				//? If there are generics we are currently reading
				if lesser > 0 && readingTypeIdentifier {
					lesser -= 1

					//? If there are no more opening tags to parse...
					if lesser == 0 {
						readingTypeIdentifier = false
					}

					// Add this token
					tokens = append(tokens, CreateToken(TokenGreater, line, column, ">", start, start))
					lmkParser.retreat(&i, &column)

					// Increase the column by the amount of characters we consumed in extra.
					column += 1
				} else {
					tokens = append(tokens, CreateToken(TokenBitwiseRShift, line, column, ">>", start, start+1))

					// Increase the column by the amount of characters we consumed in extra.
					column += 1
				}
			} else {
				tokens = append(tokens, CreateToken(TokenGreater, line, column, ">", start, start))
				lmkParser.retreat(&i, &column)

				// Increase the column by the amount of characters we consumed in extra.
				column += 1
				lesser = lesser + 1
			}
		} else if currentChar == '(' {
			start := uint32(i)
			tokens = append(tokens, CreateToken(TokenLParen, line, column, "(", start, start))

			// Increase the column count by 1
			column += 1
		} else if currentChar == ')' {
			start := uint32(i)
			tokens = append(tokens, CreateToken(TokenRParen, line, column, ")", start, start))

			// Increase the column count by 1
			column += 1
		} else if currentChar == '[' {
			start := uint32(i)
			tokens = append(tokens, CreateToken(TokenLBracket, line, column, "[", start, start))

			// Increase the column count by 1
			column += 1
		} else if currentChar == ']' {
			start := uint32(i)
			tokens = append(tokens, CreateToken(TokenLBracket, line, column, "]", start, start))

			// Increase the column count by 1
			column += 1
		} else if currentChar == '{' {
			start := uint32(i)
			tokens = append(tokens, CreateToken(TokenLBrace, line, column, "{", start, start))

			// Increase the column count by 1
			column += 1
		} else if currentChar == '}' {
			start := uint32(i)
			tokens = append(tokens, CreateToken(TokenRBrace, line, column, "}", start, start))

			// Increase the column count by 1
			column += 1
		} else {
			config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Unexpected character '%c'. This is an invalid character and it cannot be used to compose any Landmark tokens.", currentChar), line, column)
		}
	}

	// Create the end of file token...
	tokens = append(tokens, CreateToken(TokenEof, line, column, "", uint32(length-1), uint32(length-1)))

	// Return lmkParser after you are done.
	lmkParser.Tokens = tokens
	lmkParser.tokenCursor = 0
}

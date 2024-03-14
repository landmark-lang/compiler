package parser

import (
	"lmc/config"
)

func (parser *LmkParser) retreat(cursor *int, column *int) {
	*cursor -= 1
	*column -= 1
}

func (parser *LmkParser) nextTokenChar(content string, cursor *int, line *int, column *int) byte {
	*cursor += 1
	*column += 1

	if *cursor >= len(content) {
		config.PrintCompilerError(parser.File, "Unexpected end of file", *line, *column)
	}

	// Just fetch this.
	return content[*cursor]
}

func (parser *LmkParser) tokenize(content string) {
	tokens := make([]*LmkToken, 32)
	length := len(content)
	line := 1
	column := 1

	// Let us start this way.
	for i := 0; i < length; i += 1 {
		currentChar := content[i]

		// If this is a forward slash...
		if currentChar == '/' {
			next := parser.nextTokenChar(content, &i, &line, &column)

			// If this is a line comment...
			if next == '/' {

			} else if next == '*' {

			} else {
				parser.retreat(&i, &column)
			}
		}
	}

	// Create the end of file token...
	tokens = append(tokens, CreateToken(TokenEof, line, column, ""))

	// Return this after you are done.
	parser.Tokens = tokens
}

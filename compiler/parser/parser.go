package parser

import (
	"errors"
	"fmt"
	"io/fs"
	"lmc/config"
	lmk_util "lmc/util"
	"os"
	"strings"
)

type LmkParser struct {
	// The namespaces that have been parsed by this parser. It is worth noting that if a file does not change,
	// it shall not be added here.
	Namespaces []*LmkAst

	// The tokens inside of the current namespace that we are parsing.
	Tokens []*LmkToken

	// The main namespace in the current project.
	Main string

	// The file that is currently being parsed.
	File string

	// The directory that the parser is currently inside of.
	CurrentDirectory string

	// The directory where all of the source files for this project stay in.
	Root string

	// The manifest file of the current project we are inside. If this is a third party library, then this would
	// technically go all the way there too.
	Manifest config.LmkPackageManifest

	// The list of all import jobs that are currently running. This is used to identify cyclic dependencies.
	ImportJobs []string

	// The optimizer bound to this parser. This is used to make sure things go the way we want later on.
	AstOptimizer any

	// The files that have been skipped by the parser.
	skippedFiles int

	// The offset inside of the token list that the parser is at
	tokenCursor int

	// The offset inside of our import list that the parser is at.
	importCursor int
}

// Helper function used to create a new parser.
func CreateParser() *LmkParser {
	// Create.
	parser := LmkParser{
		Namespaces:       make([]*LmkAst, 0, 20),
		Tokens:           make([]*LmkToken, 0, 40),
		Main:             "",
		File:             "",
		CurrentDirectory: config.WorkingDirectory + "/src",
		Root:             config.WorkingDirectory + "/src",
		ImportJobs:       make([]string, 20),
		AstOptimizer:     nil,
		Manifest:         config.PackageManifest,

		// For the private fields...
		skippedFiles: 0,
		importCursor: 0,
		tokenCursor:  0,
	}

	// Return
	return &parser
}

// Helper function used to get the number of files which were skipped while tokenizing them. This would typically be because they haven't changed since they
// were last editted.
func (lmkParser *LmkParser) GetSkippedFiles() int {
	return lmkParser.skippedFiles
}

// Helper function used to look `ahead` tokens away from the current token in order to get a better understanding of
// syntax in a given context.
func (lmkParser *LmkParser) eat(expectedType LmkTokenType, message string) *LmkToken {
	tokenCount := len(lmkParser.Tokens)
	lmkParser.tokenCursor += 1

	//? If this is an unexpected end of this file...
	if lmkParser.tokenCursor >= tokenCount || lmkParser.Tokens[lmkParser.tokenCursor].TokenType == TokenEof {
		lastToken := lmkParser.Tokens[tokenCount-1]
		config.PrintCompilerError(lmkParser.File, "Unexpected end of file", int(lastToken.Line), int(lastToken.Column))
	}

	token := lmkParser.Tokens[lmkParser.tokenCursor]

	//? If this is not the type we wanted.
	if token.TokenType != expectedType {
		config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Unexpected token '%s'. Expected %s", token.Value, message), int(token.Line), int(token.Column))
	}

	// Since we got here, you can return the token ahead of us.
	return token
}

// Helper function used to look `ahead` tokens away from the current token in order to get a better understanding of
// syntax in a given context.
func (lmkParser *LmkParser) peek(ahead int) *LmkToken {
	tokenCount := len(lmkParser.Tokens)

	//? If this is out of bounds...
	if (lmkParser.tokenCursor+ahead >= tokenCount) || (lmkParser.tokenCursor+ahead < 0) {
		lastToken := lmkParser.Tokens[tokenCount-1]
		config.PrintCompilerError(lmkParser.File, "Unexpected end of file while reading token.", int(lastToken.Line), int(lastToken.Column))
	}

	// Since we got here, you can return the token ahead of us.
	return lmkParser.Tokens[lmkParser.tokenCursor+ahead]
}

// Helper function used to return the next token without consuming it.
func (lmkParser *LmkParser) next() *LmkToken {
	return lmkParser.peek(0)
}

// Helper function used to parse a given file. Check if the file is the main file in that given context.
func (lmkParser *LmkParser) Parse(path string, isMain bool) {
	fileContents := lmk_util.ReadSourceFile(path)

	// Next, we check for the target output directory.
	config.RuntimeError = os.MkdirAll(config.WorkingDirectory+"/build/out", 0755)

	//? If there is an error and it is not a file exists error.
	if config.RuntimeError != nil && !errors.Is(config.RuntimeError, fs.ErrExist) {
		config.PrintError(config.RuntimeError.Error())
	}

	// Provision the right file and namespace identifier.
	lmkParser.File = path
	namespaceId := lmkParser.Manifest.Name + "::" + strings.ReplaceAll(path[len(lmkParser.Root)+1:len(path)-4], string(os.PathSeparator), "::")

	// Since that is over now, we can begin to parse the file in question.
	lmkParser.tokenize(fileContents.Content)

	//* Finally, we check to see if there is any checksum file for this namespace. If there is, we skip on
	//* emitting the target code.
	checksumPath := config.WorkingDirectory + "/build/step/" + strings.ReplaceAll(namespaceId, "::", "/") + ".sum"
	checksumDirectory := checksumPath[:strings.LastIndex(checksumPath, "/")]

	// Next, we create the directory where we would store this individual checksum.
	config.RuntimeError = os.MkdirAll(checksumDirectory, 0755)

	//? If there is an error and it is not a file exists error.
	if config.RuntimeError != nil && !errors.Is(config.RuntimeError, fs.ErrExist) {
		config.PrintError(config.RuntimeError.Error())
	}

	// Now, it is time to open this checksum file...
	foundChecksum, err := os.ReadFile(checksumPath)

	//? If there is an error and it is not that this file alread exists...
	if err != nil && !errors.Is(err, fs.ErrNotExist) {
		// This is fair.
		config.RuntimeError = err

		// Report the error.
		config.PrintError(config.RuntimeError.Error())
	} else if len(foundChecksum) == 0 {
		// We do nothing.

	} else if string(foundChecksum) == fileContents.Hashcode { // If the checksum we found is identical to the old one...
		// The number of skipped files has increased.
		lmkParser.skippedFiles += 1

		// There is nothing more to do.
		return
	}

	//* If we make it to this point, it is safe to assume that the checksum file has either not been created
	//* or does not contain expected information. Therefore, we write into it.

	// TODO: Uncomment ths line to bring checksums and caching back to the compilation pipeline to speed things up.
	// config.RuntimeError = os.WriteFile(checksumPath, []byte(fileContents.Hashcode), 0755)
	// TODO: DOn't forget when everything is fine again, uncomment this line.

	//? If we have a problem...
	if config.RuntimeError != nil {
		config.PrintError(config.RuntimeError.Error())
	}

	//* Now, we can start parsing the code in this namespace.
	namespace := lmkParser.parseNamespace(namespaceId)

	// When you parse an entry point namespace...
	if isMain {
		// First, show how much we have skipped if there is anything skipped.
		fmt.Printf("✅ \033[32mBuilt %s\033[0m\n", lmkParser.Manifest.Name)
	}

	// Add this to the parser's list of namespaces.
	lmkParser.Namespaces = append(lmkParser.Namespaces, namespace)
}

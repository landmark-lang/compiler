package parser

import (
	"errors"
	"fmt"
	"io/fs"
	"lmc/config"
	lmkutil "lmc/util"
	"os"
	"strings"
)

type LmkParser struct {
	// The namespaces that have been parsed by this parser. It is worth noting that if a file does not change,
	// it shall not be added here.
	Namespaces []*LmkAst

	// The tokens inside the current namespace that we are parsing.
	Tokens []*LmkToken

	// The main namespace in the current project.
	Main string

	// The file that is currently being parsed.
	File string

	// The directory that the parser is currently inside.
	CurrentDirectory string

	// The directory where all the source files for this project stay in.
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

	// The offset inside the token list that the parser is at
	tokenCursor int

	// The offset inside our import list that the parser is at.
	importCursor int

	// All the files I have read thus far.
	sourceMeta map[string]lmkutil.LmkSourceReader

	// All the files that have been imported by this parser so far. Used to prevent race conditions and duplicating
	// logic needlessly
	importMeta map[string]*LmkAst
}

// Head Helper function used to eat a token of a given type. If the token is not of the expected type, then this would throw an error. This is used to make sure that the syntax of the code is correct.
func (parser *LmkParser) Head() *LmkToken {
	return parser.peek(0)
}

// Helper function used to look `ahead` tokens away from the current token to get a better understanding of
// syntax in a given context.
func (parser *LmkParser) eat(expectedType LmkTokenType, message string) *LmkToken {
	tokenCount := len(parser.Tokens)

	//? If this is an unexpected end of this file...
	if parser.tokenCursor >= tokenCount || parser.Tokens[parser.tokenCursor].TokenType == TokenEof {
		lastToken := parser.Tokens[tokenCount-1]
		config.PrintCompilerError(parser.File, "Unexpected end of file", int(lastToken.Line), int(lastToken.Column))
	}

	// Get the token currently here.
	token := parser.Tokens[parser.tokenCursor]

	//? If this is not the type we wanted.
	if token.TokenType != expectedType {
		config.PrintCompilerError(parser.File, fmt.Sprintf("Unexpected token '%s' (%s). Expected %s (%s)", token.Value, token.TypeName(), message, TypeNameOfTokenType(expectedType)), int(token.Line), int(token.Column))
	}

	// Move forward.
	parser.tokenCursor += 1

	// Since we got here, you can return the token ahead of us.
	return token
}

// Helper function used to check if a given file already has an import job running.
func (parser *LmkParser) hasImportJob(path string) bool {
	for i := 0; i < len(parser.ImportJobs); i += 1 {
		//? This is fine.
		if parser.ImportJobs[i] == path {
			return true
		}
	}

	return false
}

// Helper function used to create a new import job for a given imported filepath.
func (parser *LmkParser) getImportJob(path string) int {
	// Return this value.
	value := len(parser.ImportJobs)

	// Move forward.
	parser.ImportJobs = append(parser.ImportJobs, path)

	// Return the calculated value.
	return value
}

// Removes an import job by using its id
func (parser *LmkParser) removeImportJob(id int) {
	// If this is out of bounds.
	if id >= len(parser.ImportJobs) {
		config.PrintError("Internal error. Attempted to close an import job that did not exist.")
	}

	// Close this job.
	parser.ImportJobs[id] = ""
}

// Helper function used to look `ahead` tokens away from the current token to get a better understanding of
// syntax in a given context.
func (parser *LmkParser) peek(ahead int) *LmkToken {
	tokenCount := len(parser.Tokens)

	//? If this is out of bounds...
	if (parser.tokenCursor+ahead >= tokenCount) || (parser.tokenCursor+ahead < 0) {
		lastToken := parser.Tokens[tokenCount-1]
		config.PrintCompilerError(parser.File, "Unexpected end of file while reading token.", int(lastToken.Line), int(lastToken.Column))
	}

	// Since we got here, you can return the token ahead of us.
	return parser.Tokens[parser.tokenCursor+ahead]
}

// Helper function used to consume the semicolon that may or may not be optional.
func (parser *LmkParser) parseEndOfStatement() {
	parser.eat(TokenSemicolon, "a semicolon ';' that represents the end of this statement")
}

// Helper function used to return the next token without consuming it.
func (parser *LmkParser) next() *LmkToken {
	return parser.peek(0)
}

// Helper function used to return to the previous token without consuming it.
func (parser *LmkParser) previous() *LmkToken {
	return parser.peek(-1)
}

// Helper function used to move backward by a certain number of steps.
func (parser *LmkParser) rewind(steps int) {
	if parser.tokenCursor-steps < 0 {
		config.PrintError("Internal error. Attempted to rewind the token cursor to a negative value.")
	}

	parser.tokenCursor -= steps
}

// Helper function used to eat the modifiers in front of any AST inside its given scope.
func (parser *LmkParser) eatModifiers(parent *LmkAst) (flags uint32, scope uint32) {
	token := parser.next()
	scope = 0
	flags = 0

	for {
		// If this is a token at the namespace scope...
		switch token.TokenType {
		case TokenScopeNamespace:
			// If this already has bound scope...
			if (scope&ASTScope_Internal + scope&ASTScope_Declared) != 0 {
				config.PrintCompilerError(parser.File, "Duplicate use of a namespace-level access modifier on one symbol.", int(token.Line), int(token.Column))
			}

			// If this is internal...
			if token.Value == "internal" {
				scope |= ASTScope_Internal
			} else {
				scope |= ASTScope_Declared
			}
		case TokenUnsafe:
			if (flags & ASTFlag_Unsafe) != 0 {
				config.PrintCompilerError(parser.File, "Duplicate use of the 'unsafe' keyword on a single symbol.", int(token.Line), int(token.Column))
			}

			// Add the unsafe keyword.
			flags |= ASTFlag_Unsafe
		case TokenScopeClass:
			// If this is not in the right place.
			if !parent.IsClassType() {
				config.PrintCompilerError(parser.File, "Unexpected use of class-level access modifier outside of a class, base, or enum.", int(token.Line), int(token.Column))
			}

			// If this already has class-level scope.
			if (scope&ASTScope_Public + scope&ASTScope_Exclusive + scope&ASTScope_Classified) != 0 {
				config.PrintCompilerError(parser.File, "Duplicate use of a class-level access modifier on one symbol.", int(token.Line), int(token.Column))
			}

			switch token.Value {
			case "public":
				scope |= ASTScope_Public
			case "exclusive":
				scope |= ASTScope_Exclusive
			default:
				scope |= ASTScope_Classified
			}
		case TokenExternal:
			// If this is not in the right place.
			if !parent.IsOfType(AST_Namespace) {
				config.PrintCompilerError(parser.File, "Unexpected use of the 'external' keyword outside of a namespace.", int(token.Line), int(token.Column))
			}

			if (flags & ASTFlag_External) != 0 {
				config.PrintCompilerError(parser.File, "Duplicate use of the 'external' keyword on a single symbol.", int(token.Line), int(token.Column))
			}

			flags |= ASTFlag_External
		case TokenExport:
			if (flags & ASTFlag_Exported) != 0 {
				config.PrintCompilerError(parser.File, "Duplicate use of the 'exported' keyword on a single symbol.", int(token.Line), int(token.Column))
			}

			flags |= ASTFlag_Exported
		case TokenFinal:
			if (flags & ASTFlag_Final) != 0 {
				config.PrintCompilerError(parser.File, "Duplicate use of the 'final' keyword on a single symbol.", int(token.Line), int(token.Column))
			}

			flags |= ASTFlag_Final
		case TokenComptime:
			if (flags & ASTFlag_Comptime) != 0 {
				config.PrintCompilerError(parser.File, "Duplicate use of the 'comptime' keyword on a single symbol.", int(token.Line), int(token.Column))
			}

			flags |= ASTFlag_Comptime
		default:
			return scope, flags // Leave the loop.
		}

		parser.eat(token.TokenType, "") // Eat the current token.
		token = parser.next()           // Look ahead by 1
	}
}

func (parser *LmkParser) acquireImportLock(namespaceId string, ast *LmkAst) {
	if parser.hasImportLock(namespaceId) {
		return
	}

	parser.importMeta[namespaceId] = ast
}

func (parser *LmkParser) releaseImportLock(namespaceId string) {
	delete(parser.importMeta, namespaceId)
}

func (parser *LmkParser) hasImportLock(namespaceId string) bool {
	_, wasFound := parser.importMeta[namespaceId]
	return wasFound
}

func (parser *LmkParser) getImportLock(namespaceId string) *LmkAst {
	return parser.importMeta[namespaceId]
}

// Parse Helper function used to parse a given file. Check if the file is the main file in that given context.
func (parser *LmkParser) Parse(path string, isMain bool, namespaceId string) *LmkAst {
	fileContents := lmkutil.ReadSourceFile(path)

	// Next, we check for the target output directory.
	config.RuntimeError = os.MkdirAll(config.WorkingDirectory+"/build/out", 0755)

	//? If there is an error, and it is not a file exists error.
	if config.RuntimeError != nil && !errors.Is(config.RuntimeError, fs.ErrExist) {
		config.PrintError(config.RuntimeError.Error())
	}

	// Provision the right file and namespace identifier.
	parser.File = path
	parser.CurrentDirectory = path[:strings.LastIndex(path, "/")]

	// Since that is over now, we can begin to parse the file in question.
	parser.tokenize(fileContents.Content)

	//* Finally, we check to see if there is any checksum file for this namespace. If there is, we skip on
	//* emitting the target code.
	checksumPath := config.WorkingDirectory + "/build/step/" + strings.ReplaceAll(namespaceId, "::", "/") + ".sum"
	checksumDirectory := checksumPath[:strings.LastIndex(checksumPath, "/")]

	// Next, we create the directory where we would store these individual checksum.
	config.RuntimeError = os.MkdirAll(checksumDirectory, 0755)

	//? If there is an error, and it is not a file exists error.
	if config.RuntimeError != nil && !errors.Is(config.RuntimeError, fs.ErrExist) {
		config.PrintError(config.RuntimeError.Error())
	}

	// Now, it is time to open this checksum file...
	foundChecksum, err := os.ReadFile(checksumPath)

	//? If there is an error, and it is not that this file already exists...
	if err != nil && !errors.Is(err, fs.ErrNotExist) {
		// This is fair.
		config.RuntimeError = err

		// Report the error.
		config.PrintError(config.RuntimeError.Error())
	} else if len(foundChecksum) == 0 {
		// We do nothing.

	} else if string(foundChecksum) == fileContents.Hashcode { // If the checksum we found is identical to the old one...
		// The number of skipped files has increased.
		parser.skippedFiles += 1

		// There is nothing more to do.
		return nil
	}

	//* Now, we can start parsing the code in this namespace.
	namespace := parser.parseNamespace(namespaceId)

	// When you parse an entry point namespace...
	if isMain {
		// First, show how much we have skipped if there is anything skipped.
		fmt.Printf("✅ \033[32mBuilt %s\033[0m\n", parser.Manifest.Name)
	}

	//* If we make it to this point, it is safe to assume that the checksum file has either not been created
	//* or does not contain expected information. Therefore, we write into it.
	parser.sourceMeta[checksumPath] = fileContents

	// Add this to the parser's list of namespaces.
	parser.Namespaces = append(parser.Namespaces, namespace)

	// Return the namespace
	return namespace
}

// CreateParser Helper function used to create a new parser.
func CreateParser() *LmkParser {
	// Create.
	parser := LmkParser{
		Namespaces:       make([]*LmkAst, 0, 20),
		Tokens:           make([]*LmkToken, 0, 40),
		Main:             "",
		File:             "",
		CurrentDirectory: config.WorkingDirectory + "/src",
		Root:             config.WorkingDirectory + "/src",
		ImportJobs:       make([]string, 0, 20),
		AstOptimizer:     nil,
		Manifest:         config.PackageManifest,

		// For the private fields...
		skippedFiles: 0,
		importCursor: 0,
		tokenCursor:  0,
		sourceMeta:   make(map[string]lmkutil.LmkSourceReader),
		importMeta:   make(map[string]*LmkAst),
	}

	// Configure the token lookups.
	parser.createTokenLookups()

	//? If we are in debug mode, we want to print out the manifest of the current project.
	if config.DebugMode {
		fmt.Printf("📦 \033[34mManifest for %s:\033[0m\n", parser.Manifest.Name)

		fmt.Printf("  - Version: %s\n", parser.Manifest.Version)
		fmt.Printf("  - Description: %s\n", parser.Manifest.Description)
		fmt.Printf("  - Author: %s\n", parser.Manifest.Author)
		fmt.Printf("  - License: %s\n", parser.Manifest.License)

		if len(parser.Manifest.Dependencies) > 0 {
			fmt.Printf("  - Dependencies:\n")
			for _, dep := range parser.Manifest.Dependencies {
				fmt.Printf("	- %s\n", dep.Name)
				fmt.Printf("	  - Version: %s\n", dep.Version)
				fmt.Printf("	  - Distribution: %s\n", dep.Dist)
			}
		} else {
			fmt.Printf("  - Dependencies: None\n")
		}

		if len(parser.Manifest.DevDependencies) > 0 {
			fmt.Printf("  - BuildDependencies:\n")
			for _, dep := range parser.Manifest.DevDependencies {
				fmt.Printf("    - %s\n", dep.Name)
				fmt.Printf("      - Version: %s\n", dep.Version)
				fmt.Printf("      - Distribution: %s\n", dep.Dist)
			}
		}
	}

	// Return
	return &parser
}

// GetSkippedFiles Helper function used to get the number of files which were skipped while tokenizing them. This would typically be because they haven't changed since they
// were last edited.
func (parser *LmkParser) GetSkippedFiles() int {
	return parser.skippedFiles
}

// WriteChecksums Helper function used to print checksums for all the files that we have parsed. This is used to make sure that we can skip files that haven't changed since
// the last time we built them. We should only ever call this after we have finished parsing all the files in the project, and we should only call this once
// per build.
func (parser *LmkParser) WriteChecksums() error {
	for path, fileContents := range parser.sourceMeta {
		err := os.WriteFile(path, []byte(fileContents.Hashcode), 0755)

		//? If we have a problem...
		if err != nil {
			return err
		}
	}

	return nil
}

package parser

import (
	"errors"
	"fmt"
	"io/fs"
	"lmc/config"
	"os"
	"path"
	"strings"
)

// Utility function used to terminate parsing because we found BS in a namespace.
func (lmkParser *LmkParser) terminateBecauseOfUnexpectedToken(token *LmkToken) {
	config.PrintCompilerError(lmkParser.File, fmt.Sprintf("Unexpected token '%s'(%d) in a namespace body. Expected a function, class, enum, base, attribute, or variable declaration; a base implementation; or an include type statement.", token.Value, token.TokenType), int(token.Line), int(token.Column))
}

// Helper function used to import a given file from the standard library.
func (lmkParser *LmkParser) importFromStdlib(context *LmkAst, name string) *LmkAst {
	path := config.LandmarkStdPath

	// Read this directory.
	_, err := os.ReadDir(path)

	//? If the standard library is not in this installation....
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Could not find the standard library. This is a critical error hence compilation would be aborted. Should have been at \"%s\"", path))
	}

	// Find the necessary file.
	fname := strings.Replace(name, "std:", "/", 1)
	fname = path + fname + ".lmk"

	// Check if the file exists.
	_, err = os.Stat(fname)

	//? If the standard library is not in this installation....
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Bad import. The specified import file (which is '%s') does not exist.", fname))
	}

	//? This is fair enough.
	oldTokens := lmkParser.Tokens
	oldFile := lmkParser.File
	oldDirectory := lmkParser.CurrentDirectory
	oldManifest := lmkParser.Manifest
	oldCursor := lmkParser.tokenCursor

	// Do the string replacement jobs...
	namespaceId := strings.ReplaceAll(name, ":", "::")
	namespaceId = strings.ReplaceAll(namespaceId, "/", "::")
	namespaceId, _ = strings.CutSuffix(namespaceId, ".lmk")

	//? If we find this import.
	if context.AsNamespace().getImport(namespaceId) != nil {
		config.PrintCompilerWarning(fname, "Skipping an import because this import has already been made at this scope.", 1, 1)
	}

	// Switch our context up.
	lmkParser.File = fname

	// Parse the namespace in question.
	namespace := lmkParser.Parse(fname, false, namespaceId)

	// Restore the state.
	lmkParser.Tokens = oldTokens
	lmkParser.File = oldFile
	lmkParser.CurrentDirectory = oldDirectory
	lmkParser.Manifest = oldManifest
	lmkParser.tokenCursor = oldCursor

	// Return null.
	return namespace
}

// Helper function used to import a given file from the project itself using the absolute path navigation scheme.
func (lmkParser *LmkParser) importFromSelf(context *LmkAst, name string) *LmkAst {
	path := lmkParser.CurrentDirectory

	// Read this directory.
	_, err := os.ReadDir(path)

	//? If the standard library is not in this installation....
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Could not find the root directory of this project. This is a critical error hence compilation would be aborted. Should have been at \"%s\"", path))
	}

	// Find the necessary file.
	fname := strings.Replace(name, "self:", string(os.PathSeparator), 1)
	fname = path + fname + ".lmk"

	// Check if the file exists.
	_, err = os.Stat(fname)

	//? If the standard library is not in this installation....
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Bad import. The specified import file (which is '%s') does not exist.", fname))
	}

	//? This is fair enough.
	oldTokens := lmkParser.Tokens
	oldFile := lmkParser.File
	oldDirectory := lmkParser.CurrentDirectory
	oldManifest := lmkParser.Manifest
	oldCursor := lmkParser.tokenCursor

	// Do the string replacement jobs...
	namespaceId := strings.ReplaceAll(name, ":", "::")
	namespaceId = strings.ReplaceAll(namespaceId, "/", "::")
	namespaceId, _ = strings.CutSuffix(namespaceId, ".lmk")

	//? If we find this import.
	if context.AsNamespace().getImport(namespaceId) != nil {
		config.PrintCompilerWarning(fname, "Skipping an import because this import has already been made at this scope.", 1, 1)
	}

	// Switch our context up.
	lmkParser.File = fname

	// Parse the namespace in question.
	namespace := lmkParser.Parse(fname, false, namespaceId)

	// Restore the state.
	lmkParser.Tokens = oldTokens
	lmkParser.File = oldFile
	lmkParser.CurrentDirectory = oldDirectory
	lmkParser.Manifest = oldManifest
	lmkParser.tokenCursor = oldCursor

	// Return null.
	return namespace
}

// Helper function used to import from a third party library.
func (lmkParser *LmkParser) importFromLibrary(context *LmkAst, name string) *LmkAst {
	path := config.LandmarkLibPath

	// Find the necessary file.
	dependencySegments := strings.Split(name, ":")
	fname := string(os.PathSeparator) + dependencySegments[0] + string(os.PathSeparator)

	// Next, we look for for our dependencies
	importInfo := lmkParser.Manifest.GetDependency(dependencySegments[0])

	// If this is not defined...
	if importInfo == nil {
		token := lmkParser.peek(-1)
		config.PrintCompilerError(lmkParser.File, fmt.Sprintf("The application '%s' has no such dependency '%s'. You are not allowed to import from a library which was not explicitly described as a dependency.", lmkParser.Manifest.Name, dependencySegments[0]), int(token.Line), int(token.Column))
	}

	// Finish up the file name here.
	fname = fname + fmt.Sprintf("%d", importInfo.VersionCode) + string(os.PathSeparator)

	// This should be the end of the import kini
	fname = path + fname

	// The base directory for this dependency.
	baseDirectory := fname

	// Now, let us parse this one to maintain state.
	_, err := os.ReadDir(fname)

	//? If the standard library is not in this installation....
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Could not find the version '%s' of the dependency \"%s\" installed locally. Try running 'lmk get all'", importInfo.Version, fname))
	}

	//? Save the old state.
	oldTokens := lmkParser.Tokens
	oldFile := lmkParser.File
	oldDirectory := lmkParser.CurrentDirectory
	oldManifest := lmkParser.Manifest
	oldCursor := lmkParser.tokenCursor

	// The filename should include something extra.
	fname = fname + "src" + string(os.PathSeparator) + dependencySegments[1] + ".lmk"

	// Check if the file exists.
	_, err = os.Stat(fname)

	//? If the standard library is not in this installation....
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Bad import. The specified import file (which is '%s') does not exist.", fname))
	}

	// Now, start changing the state slowly.
	lmkParser.File = fname
	lmkParser.Manifest = *config.GetManifestUsing(baseDirectory)

	// Do the string replacement jobs...
	namespaceId := strings.ReplaceAll(name, ":", "::")
	namespaceId = strings.ReplaceAll(namespaceId, "/", "::")
	namespaceId, _ = strings.CutSuffix(namespaceId, ".lmk")

	//? If we find this import.
	if context.AsNamespace().getImport(namespaceId) != nil {
		config.PrintCompilerWarning(fname, "Skipping an import because this import has already been made at this scope.", 1, 1)
	}

	// Parse the namespace in question.
	namespace := lmkParser.Parse(fname, false, namespaceId)

	// Restore the state.
	lmkParser.Tokens = oldTokens
	lmkParser.File = oldFile
	lmkParser.CurrentDirectory = oldDirectory
	lmkParser.Manifest = oldManifest
	lmkParser.tokenCursor = oldCursor

	// Return null.
	return namespace
}

// Helper function used to import from this project with relative path syntax.
func (lmkParser *LmkParser) importWithRelative(context *LmkAst, name string) *LmkAst {
	// Clean this out.
	fname := path.Clean(lmkParser.CurrentDirectory + string(os.PathSeparator) + name + ".lmk")

	// Check if the file exists.
	_, err := os.Stat(fname)

	//? If the standard library is not in this installation....
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Bad import. The specified import file (which is '%s') does not exist.", fname))
	}

	//? This is fair enough.
	oldTokens := lmkParser.Tokens
	oldFile := lmkParser.File
	oldDirectory := lmkParser.CurrentDirectory
	oldManifest := lmkParser.Manifest
	oldCursor := lmkParser.tokenCursor

	// Do the string replacement jobs...
	namespaceId := strings.ReplaceAll(name, ":", "::")
	namespaceId = strings.ReplaceAll(namespaceId, "/", "::")
	namespaceId, _ = strings.CutSuffix(namespaceId, ".lmk")

	//? If we find this import.
	if context.AsNamespace().getImport(namespaceId) != nil {
		config.PrintCompilerWarning(fname, "Skipping an import because this import has already been made at this scope.", 1, 1)
	}

	// Switch our context up.
	lmkParser.File = fname

	// Parse the namespace in question.
	namespace := lmkParser.Parse(fname, false, namespaceId)

	// Restore the state.
	lmkParser.Tokens = oldTokens
	lmkParser.File = oldFile
	lmkParser.CurrentDirectory = oldDirectory
	lmkParser.Manifest = oldManifest
	lmkParser.tokenCursor = oldCursor

	// Return null.
	return namespace
}

// Helper function used to parse an include statement.
func (lmkParser *LmkParser) parseImportDirective(context *LmkAst) {
	lmkParser.eat(TokenInclude, "an 'import' token.") // Eat the import token.

	// Fetching this.
	token := lmkParser.eat(TokenLiteralString, "a string literal that denotes the URI or path of the imported namespace.")

	// Moving this
	path := token.Value

	//? If this is an illegal import.
	if path == "self:main" {
		config.PrintCompilerError(lmkParser.File, "Illegal import instruction. No namespace is authorized to import the main namespace.", int(token.Line), int(token.Column))
	}

	//? If there is another import job running for this one.
	if lmkParser.hasImportJob(path) {
		config.PrintCompilerError(lmkParser.File, "Found an infinitely recursive dependency. This means that this was imported while an import job was already runnning for it.", int(token.Line), int(token.Column))
	}

	// Create a new import job
	jobId := lmkParser.getImportJob(path)

	// This is fine.
	var namespace *LmkAst

	// If this is fine in its own way.
	if strings.HasPrefix(path, "std:") {
		namespace = lmkParser.importFromStdlib(context, path)
	} else if strings.HasPrefix(path, "self:") {
		namespace = lmkParser.importFromSelf(context, path)
	} else if strings.Contains(path, ":") {
		namespace = lmkParser.importFromLibrary(context, path)
	} else {
		namespace = lmkParser.importWithRelative(context, path)
	}

	// At the end of everything probably.
	token = lmkParser.next()

	// Detect and utilize and aliased import.
	if token.TokenType == TokenAs {
		lmkParser.eat(TokenAs, "the `as` token before specifying the identifier you wish to use as the alias for this import.")

		// This is where we get the ID of this namespace variable.
		token = lmkParser.eat(TokenIdentifier, "an identifier you wish to use for this aliased import.")

		// Now to tweak the namespace we built...
		namespaceDeclaration := InitAST(AST_VariableDeclaration, context, context, token.Line, token.Column)
		namespaceDeclaration.Id = token.Value
		namespaceDeclaration.Scope = ASTScope_Internal
		namespaceDeclaration.Flags = ASTFlag_Static
		decl := namespaceDeclaration.AsVariable()
		decl.InitialValue = namespace

		// Next, add it as a child to this namespace.
		context.AsNamespace().Children.AddChild(namespaceDeclaration)
	} else {
		context.AsNamespace().Imports = append(context.AsNamespace().Imports, namespace)
	}

	// Close this import job.
	lmkParser.removeImportJob(jobId)
	lmkParser.parseEndOfStatement()
}

// Helper function used to declare the alias of a type.
func (lmkParser *LmkParser) parseTypeAlias(context *LmkAst) {
	// TODO: Actually do something meaningful here.
}

// Utility function used to parse all other kinds of statements that would be in a namespace.
func (lmkParser *LmkParser) parseStatementInNamespace(context *LmkAst) *LmkAst {
	// First, what we do is eat the modifiers.
	scope, flags := lmkParser.eatModifiers(context)

	// Look at the next token.
	token := lmkParser.next()

	//? Next, calculate and spawn the AST.
	var ast *LmkAst

	//? If this is a base declaration.
	switch token.TokenType {
	case TokenBase: // Found base declaration?
		ast = lmkParser.parseBaseDeclaration(context, flags, scope)
	case TokenImplement:
		ast = lmkParser.parseBaseImplementation(context, flags, scope)
	case TokenFunction:
		ast = lmkParser.parseFunctionDeclaration(context, context, flags, scope)
	case TokenClass: // Found class declaration?
		ast = lmkParser.parseClassDeclaration(context, flags, scope)
	case TokenEnum:
		ast = lmkParser.parseEnumDeclaration(context, flags, scope)
	case TokenLet:
		ast = lmkParser.parseVariableDeclaration(context, context)
	}

	// If this is not nil...
	if ast != nil {
		ast.Flags = flags
		ast.Scope = scope
	}

	return ast
}

// Utility function used to parse a namespace using its ID. It is worth noting that this simplifies the process a whole lot.
func (lmkParser *LmkParser) parseNamespace(namespaceId string) *LmkAst {
	ast := InitAST(AST_Namespace, nil, nil, 1, 1)
	namespace := ast.AsNamespace()

	//? Save the alias.
	ast.Alias = namespaceId
	ast.Id = namespaceId
	ast.Source = lmkParser.File

	//? Import the standard library IF this is not from the standard library
	if !strings.HasPrefix(namespaceId, "std::") {
		ast.AsNamespace().Imports = append(ast.AsNamespace().Imports, lmkParser.importFromStdlib(ast, "std:std"))
	}

	// Get the current token.
	token := lmkParser.next()

	//? While this is not the end of the file...
	for token.TokenType != TokenEof {
		switch token.TokenType {
		case TokenInclude:
			lmkParser.parseImportDirective(ast)
		case TokenTypeDeclaration:
			lmkParser.parseTypeAlias(ast)
		default:
			child := lmkParser.parseStatementInNamespace(ast)

			//? If this failed.
			if child == nil {
				lmkParser.terminateBecauseOfUnexpectedToken(token)
			}

			//? Add a child as necessary.
			namespace.Children.AddChild(child)
		}

		// Move to the next token.
		token = lmkParser.next()
	}

	// Return AST.
	return ast
}

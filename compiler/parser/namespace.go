package parser

import (
	"errors"
	"fmt"
	"io/fs"
	"lmc/config"
	"os"
	"path"
	"path/filepath"
	"strings"
)

// Utility function used to terminate parsing because we found BS in a namespace.
func (parser *LmkParser) terminateBecauseOfUnexpectedToken(token *LmkToken) {
	config.PrintCompilerError(parser.File, fmt.Sprintf("Unexpected token '%s'(%d) in a namespace body. Expected a function, class, enum, base, attribute, or variable declaration; a base implementation; or an include type statement.", token.Value, token.TokenType), int(token.Line), int(token.Column))
}

// Helper function used to import a given file from the standard library.
func (parser *LmkParser) importFromStdlib(context *LmkAst, name string) *LmkAst {
	stdPath := config.LandmarkStdPath
	var namespace *LmkAst

	// Read this directory.
	_, err := os.ReadDir(stdPath)

	//? If the standard library is not in this installation....
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Could not find the standard library. This is a critical error hence compilation would be aborted. Should have been at \"%s\"", stdPath))
	}

	// Find the necessary file.
	fname := strings.Replace(name, "std:", "/", 1)
	fname = stdPath + fname + ".lmk"

	// Check if the file exists.
	_, err = os.Stat(fname)

	//? If the standard library is not in this installation....
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Bad import. The specified import file (which is '%s') does not exist.", fname))
	}

	//? This is fair enough.
	oldTokens := parser.Tokens
	oldFile := parser.File
	oldDirectory := parser.CurrentDirectory
	oldManifest := parser.Manifest
	oldCursor := parser.tokenCursor

	// Do the string replacement jobs...
	namespaceId := strings.ReplaceAll(name, ":", "::")
	namespaceId = strings.ReplaceAll(namespaceId, "/", "::")
	namespaceId, _ = strings.CutSuffix(namespaceId, ".lmk")
	namespaceId = strings.ToLower(namespaceId)

	//? Only if we are allowed to import...
	if parser.acquireImportLock(namespaceId) {
		//? If we find this import.
		if foundImport := context.AsNamespace().getImport(namespaceId); foundImport != nil {
			config.PrintCompilerWarning(fname, "Skipping an import because this import has already been made at this scope.", 1, 1)
			return foundImport
		}

		// Switch our context up.
		parser.File = fname

		// Parse the namespace in question.
		namespace = parser.Parse(fname, false, namespaceId)
	}

	// Restore the state.
	parser.Tokens = oldTokens
	parser.File = oldFile
	parser.CurrentDirectory = oldDirectory
	parser.Manifest = oldManifest
	parser.tokenCursor = oldCursor

	// Return null.
	return namespace
}

// Helper function used to import a given file from the project itself using the absolute path navigation scheme.
func (parser *LmkParser) importFromSelf(context *LmkAst, name string) *LmkAst {
	importPath := parser.CurrentDirectory
	var namespace *LmkAst

	// Read this directory.
	_, err := os.ReadDir(importPath)

	//? If the standard library is not in this installation...
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Could not find the root directory of this project. This is a critical error hence compilation would be aborted. Should have been at \"%s\"", importPath))
	}

	// Find the necessary file.
	fname := strings.Replace(name, "self:", string(os.PathSeparator), 1)
	fname = importPath + fname + ".lmk"

	// Check if the file exists.
	_, err = os.Stat(fname)

	//? If the standard library is not in this installation...
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Bad import. The specified import file (which is '%s') does not exist.", fname))
	}

	//? This is fair enough.
	oldTokens := parser.Tokens
	oldFile := parser.File
	oldDirectory := parser.CurrentDirectory
	oldManifest := parser.Manifest
	oldCursor := parser.tokenCursor

	// Do the string replacement jobs...
	namespaceId := strings.ReplaceAll(name, "self:", parser.Manifest.Name+"::")
	namespaceId = strings.ReplaceAll(namespaceId, ":", "::")
	namespaceId = strings.ReplaceAll(namespaceId, "/", "::")
	namespaceId, _ = strings.CutSuffix(namespaceId, ".lmk")
	namespaceId = strings.ToLower(namespaceId)

	//? Only if we are allowed to import...
	if parser.acquireImportLock(namespaceId) {
		if foundImport := context.AsNamespace().getImport(namespaceId); foundImport != nil {
			config.PrintCompilerWarning(fname, "Skipping an import because this import has already been made at this scope.", 1, 1)
			return foundImport
		}

		// Switch our context up.
		parser.File = fname

		// Parse the namespace in question.
		namespace = parser.Parse(fname, false, namespaceId)
	}

	// Restore the state.
	parser.Tokens = oldTokens
	parser.File = oldFile
	parser.CurrentDirectory = oldDirectory
	parser.Manifest = oldManifest
	parser.tokenCursor = oldCursor

	// Return null.
	return namespace
}

// Helper function used to import from a third party library.
func (parser *LmkParser) importFromLibrary(context *LmkAst, name string) *LmkAst {
	libPath := config.LandmarkLibPath
	var namespace *LmkAst

	// Find the necessary file.
	dependencySegments := strings.Split(name, ":")
	fname := string(os.PathSeparator) + dependencySegments[0] + string(os.PathSeparator)

	// Next, we look for our dependencies
	importInfo := parser.Manifest.GetDependency(dependencySegments[0])

	// If this is not defined...
	if importInfo == nil {
		token := parser.peek(-1)
		config.PrintCompilerError(parser.File, fmt.Sprintf("The application '%s' has no such dependency '%s'. You are not allowed to import from a library which was not explicitly described as a dependency.", parser.Manifest.Name, dependencySegments[0]), int(token.Line), int(token.Column))
		return nil
	}

	// Finish up the file name here.
	fname = fname + fmt.Sprintf("%d", importInfo.VersionCode) + string(os.PathSeparator)

	// This should be the end of the import kini
	fname = libPath + fname

	// The base directory for this dependency.
	baseDirectory := fname

	// Now, let us parse this one to maintain state.
	_, err := os.ReadDir(fname)

	//? If the standard library is not in this installation....
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Could not find the version '%s' of the dependency \"%s\" installed locally. Try running 'lmk get all'", importInfo.Version, fname))
	}

	//? Save the old state.
	oldTokens := parser.Tokens
	oldRoot := parser.Root
	oldFile := parser.File
	oldDirectory := parser.CurrentDirectory
	oldManifest := parser.Manifest
	oldCursor := parser.tokenCursor

	// The filename should include something extra.
	fname = fname + "src" + string(os.PathSeparator) + dependencySegments[1] + ".lmk"

	// Check if the file exists.
	_, err = os.Stat(fname)

	//? If the standard library is not in this installation....
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Bad import. The specified import file (which is '%s') does not exist.", fname))
	}

	// Now, start changing the state slowly.
	parser.File = fname
	parser.Manifest = *config.GetManifestUsing(baseDirectory)
	parser.Root = baseDirectory + "src"

	// Do the string replacement jobs...
	namespaceId := strings.ReplaceAll(name, ":", "::")
	namespaceId = strings.ReplaceAll(namespaceId, "/", "::")
	namespaceId, _ = strings.CutSuffix(namespaceId, ".lmk")
	namespaceId = strings.ToLower(namespaceId)

	//? Only if we are allowed to import...
	if parser.acquireImportLock(namespaceId) {
		if foundImport := context.AsNamespace().getImport(namespaceId); foundImport != nil {
			config.PrintCompilerWarning(fname, "Skipping an import because this import has already been made at this scope.", 1, 1)
			return foundImport
		}

		// Parse the namespace in question.
		namespace = parser.Parse(fname, false, namespaceId)
	}

	// Restore the state.
	parser.Root = oldRoot
	parser.Tokens = oldTokens
	parser.File = oldFile
	parser.CurrentDirectory = oldDirectory
	parser.Manifest = oldManifest
	parser.tokenCursor = oldCursor

	// Return null.
	return namespace
}

// Helper function used to import from this project with relative path syntax.
func (parser *LmkParser) importWithRelative(context *LmkAst, name string) *LmkAst {
	// Clean this out.
	fname, err := filepath.Abs(path.Clean(parser.CurrentDirectory + string(os.PathSeparator) + name + ".lmk"))
	var namespace *LmkAst

	//? Okay then.
	if err != nil {
		token := parser.peek(-1)
		config.PrintCompilerError(parser.File, fmt.Sprintf("Bad import. The specified import file (which is '%s') does not exist.", fname), int(token.Line), int(token.Column))
	}

	// Check if the file exists.
	_, err = os.Stat(fname)

	//? If the standard library is not in this installation....
	if err != nil && errors.Is(err, fs.ErrNotExist) {
		config.PrintError(fmt.Sprintf("Bad import. The specified import file (which is '%s') does not exist.", fname))
	}

	//? This is fair enough.
	oldTokens := parser.Tokens
	oldFile := parser.File
	oldDirectory := parser.CurrentDirectory
	oldManifest := parser.Manifest
	oldCursor := parser.tokenCursor

	// Do the string replacement jobs...
	namespaceId, _ := strings.CutPrefix(fname, parser.Root)
	namespaceId, _ = strings.CutPrefix(namespaceId, string(os.PathSeparator))
	namespaceId = parser.Manifest.Name + "::" + strings.TrimSuffix(namespaceId, ".lmk")
	namespaceId = strings.ReplaceAll(namespaceId, ":", "::")
	namespaceId = strings.ReplaceAll(namespaceId, "/", "::")
	namespaceId, _ = strings.CutSuffix(namespaceId, ".lmk")
	namespaceId = strings.ToLower(namespaceId)

	//? Only if we are allowed to import...
	if parser.acquireImportLock(namespaceId) {
		//? If we find this import.
		if foundImport := context.AsNamespace().getImport(namespaceId); foundImport != nil {
			config.PrintCompilerWarning(fname, "Skipping an import because this import has already been made at this scope.", 1, 1)
			return foundImport
		}

		// Switch our context up.
		parser.File = fname

		// Parse the namespace in question.
		namespace = parser.Parse(fname, false, namespaceId)
	}

	// Restore the state.
	parser.Tokens = oldTokens
	parser.File = oldFile
	parser.CurrentDirectory = oldDirectory
	parser.Manifest = oldManifest
	parser.tokenCursor = oldCursor

	// Return null.
	return namespace
}

// Helper function used to parse an include statement.
func (parser *LmkParser) parseImportDirective(context *LmkAst) {
	parser.eat(TokenInclude, "an 'import' token.") // Eat the import token.

	// Fetching this.
	token := parser.eat(TokenLiteralString, "a string literal that denotes the URI or path of the imported namespace.")

	// Moving this
	importPath := token.Value

	//? If this is an illegal import.
	if importPath == "self:main" {
		config.PrintCompilerError(parser.File, "Illegal import instruction. No namespace is authorized to import the main namespace.", int(token.Line), int(token.Column))
	}

	//? If there is another import job running for this one.
	if parser.hasImportJob(importPath) {
		config.PrintCompilerError(parser.File, "Found an infinitely recursive dependency. This means that this was imported while an import job was already runnning for it.", int(token.Line), int(token.Column))
	}

	// Create a new import job
	jobId := parser.getImportJob(importPath)

	// This is fine.
	var namespace *LmkAst

	// If this is fine in its own way.
	if strings.HasPrefix(importPath, "std:") {
		namespace = parser.importFromStdlib(context, importPath)
	} else if strings.HasPrefix(importPath, "self:") {
		namespace = parser.importFromSelf(context, importPath)
	} else if strings.Contains(importPath, ":") {
		namespace = parser.importFromLibrary(context, importPath)
	} else {
		namespace = parser.importWithRelative(context, importPath)
	}

	// At the end of everything, probably.
	token = parser.next()

	// Detect and use and aliased import.
	if token.TokenType == TokenAs {
		parser.eat(TokenAs, "the `as` token before specifying the identifier you wish to use as the alias for this import.")

		// This is where we get the ID of this namespace variable.
		token = parser.eat(TokenIdentifier, "an identifier you wish to use for this aliased import.")

		// Now to tweak the namespace we built...
		namespaceDeclaration := InitAST(AST_VariableDeclaration, context, context, token.Line, token.Column)
		namespaceDeclaration.Id = token.Value
		namespaceDeclaration.Scope = ASTScope_Internal
		namespaceDeclaration.Flags = ASTFlag_Static
		decl := namespaceDeclaration.AsVariable()
		decl.InitialValue = namespace

		// Next, add it as a child to this namespace.
		context.AsNamespace().Children.AddChild(namespaceDeclaration)
	} else if namespace != nil {
		context.AsNamespace().Imports = append(context.AsNamespace().Imports, namespace)
	}

	// Close this import job.
	defer parser.removeImportJob(jobId)
	defer parser.parseEndOfStatement()
}

// Utility function used to parse all other kinds of statements that would be in a namespace.
func (parser *LmkParser) parseStatementInNamespace(context *LmkAst) *LmkAst {
	// First, what we do is eat the modifiers.
	scope, flags := parser.eatModifiers(context)

	// Look at the next token.
	token := parser.next()

	//? Next, calculate and spawn the AST.
	var ast *LmkAst

	//? If this is a base declaration.
	switch token.TokenType {
	case TokenBase: // Found base declaration?
		ast = parser.parseBaseDeclaration(context, flags, scope)
	case TokenImplement:
		ast = parser.parseBaseImplementation(context, flags, scope)
	case TokenFunction:
		ast = parser.parseFunctionDeclaration(context, context, flags, scope)
	case TokenClass: // Found class declaration?
		ast = parser.parseClassDeclaration(context, flags, scope)
	case TokenEnum:
		ast = parser.parseEnumDeclaration(context, flags, scope)
	case TokenLet:
		ast = parser.parseVariableDeclaration(context, context)
	case TokenTypeDeclaration:
		ast = parser.parseTypeAlias(context)
	default:
		config.PrintCompilerError(parser.File, fmt.Sprintf("Unexpected token '%s'(%d) in a namespace body. Expected a function, class, enum, base, attribute, or variable declaration; a base implementation; or an include type statement.", token.Value, token.TokenType), int(token.Line), int(token.Column))
	}

	// If this is not nil...
	if ast != nil {
		ast.Flags = flags
		ast.Scope = scope
	}

	return ast
}

// Utility function used to parse a namespace using its ID. It is worth noting that this simplifies the process a whole lot.
func (parser *LmkParser) parseNamespace(namespaceId string) *LmkAst {
	ast := InitAST(AST_Namespace, nil, nil, 1, 1)
	namespace := ast.AsNamespace()

	//? Save the alias.
	ast.Alias = namespaceId
	ast.Id = namespaceId
	ast.Source = parser.File

	//? Import the standard library IF this is not from the standard library
	if !strings.HasPrefix(namespaceId, "std::") {
		ast.AsNamespace().Imports = append(ast.AsNamespace().Imports, parser.importFromStdlib(ast, "std:std"))
	}

	// Get the current token.
	token := parser.next()

	//? While this is not the end of the file...
	for token.TokenType != TokenEof {
		switch token.TokenType {
		case TokenInclude:
			parser.parseImportDirective(ast)
		case TokenTypeDeclaration:
			parser.parseTypeAlias(ast)
		default:
			child := parser.parseStatementInNamespace(ast)

			//? If this failed.
			if child == nil {
				parser.terminateBecauseOfUnexpectedToken(token)
			}

			//? Add a child as necessary.
			namespace.Children.AddChild(child)
		}

		// Move to the next token.
		token = parser.next()
	}

	// Return AST.
	return ast
}

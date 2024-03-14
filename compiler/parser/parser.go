package parser

import (
	"errors"
	"io/fs"
	"lmc/config"
	lmk_util "lmc/util"
	"os"
	"strconv"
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

func CreateParser() *LmkParser {
	parser := LmkParser{
		Namespaces:       make([]*LmkAst, 20),
		Tokens:           make([]*LmkToken, 40),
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

	return &parser
}

func (parser *LmkParser) Parse(path string, isMain bool) {
	fileContents := lmk_util.ReadSourceFile(path)

	// Next, we check for the target output directory.
	config.RuntimeError = os.MkdirAll(config.WorkingDirectory+"/build/out", 0755)

	//? If there is an error and it is not a file exists error.
	if config.RuntimeError != nil && !errors.Is(config.RuntimeError, fs.ErrExist) {
		config.PrintError(config.RuntimeError.Error())
	}

	// Provision the right file and namespace identifier.
	parser.File = path
	namespaceId := parser.Manifest.Name + "::" + strings.ReplaceAll(path[len(parser.Root)+1:len(path)-4], string(os.PathSeparator), "::")

	// Since that is over now, we can begin to parse the file in question.
	parser.tokenize(fileContents.Content)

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
	foundChecksumStr, err := os.ReadFile(checksumPath)

	//? If there is an error and it is not that this file alread exists...
	if err != nil && !errors.Is(err, fs.ErrNotExist) {
		// This is fair.
		config.RuntimeError = err

		// Report the error.
		config.PrintError(config.RuntimeError.Error())
	} else if len(foundChecksumStr) == 0 {
		// We do nothing.
	} else {
		foundChecksum, err := strconv.ParseUint(string(foundChecksumStr), 16, 64)

		//? If this is not fair.
		if err != nil {
			// This is fair.
			config.RuntimeError = err

			// Report the error.
			config.PrintError(config.RuntimeError.Error())
		}

		// If the checksum we found is identical to the old one...
		if foundChecksum == fileContents.Hashcode {
			// The number of skipped files has increased.
			parser.skippedFiles += 1

			// There is nothing more to do.
			return
		}
	}

	//* If we make it to this point, it is safe to assume that the checksum file has either not been created
	//* or does not contain expected information. Therefore, we write into it.
	config.RuntimeError = os.WriteFile(checksumPath, []byte(strconv.FormatUint(fileContents.Hashcode, 16)), 0755)

	//? If we have a problem...
	if config.RuntimeError != nil {
		config.PrintError(config.RuntimeError.Error())
	}

	//* Now, we can emit our target code.
}

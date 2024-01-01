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
	Namespaces       []*LmkAst
	Tokens           []*LmkToken
	Main             string
	File             string
	CurrentDirectory string
	Root             string
	Manifest         config.LmkPackageManifest
	ImportJobs       []string
	AstOptimizer     any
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
	}

	return &parser
}

func (parser *LmkParser) Parse(path string) {
	fileContents := lmk_util.ReadSourceFile(path)

	// Next, we check for the checksum in a specific file.
	config.RuntimeError = os.MkdirAll(config.WorkingDirectory+"/build/out", 0755)

	//? If there is an error and it is not a file exists error.
	if config.RuntimeError != nil && !errors.Is(config.RuntimeError, fs.ErrExist) {
		config.PrintError(config.RuntimeError.Error())
	}

	//* Next, we check to see if there is any checksum file for this namespace.
	namespaceId := parser.Manifest.Name + "::" + strings.ReplaceAll(path[len(parser.Root)+1:len(path)-4], string(os.PathSeparator), "::")

	// Now print out the namespace.
	fmt.Println(namespaceId)
	fmt.Printf("%d\n", fileContents.Hashcode)
}

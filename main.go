// Golang program to illustrate the
// concept of parsing json to struct
package main

import (
	"fmt"
	"lmc/compiler"
	"lmc/config"
	lmk_util "lmc/util"
	"os"
	"path/filepath"
	"strings"
)

// This function is used tn configure the Landmark root directory, standard library directory, and third party
// libraries directory.
func configureDirectories(executablePath string) {
	// The last index we should find a forward slash.
	slashIndex := strings.LastIndex(executablePath, "bin/lmc")

	// This is the root path
	config.LandmarkRootPath, config.RuntimeError = filepath.Abs(executablePath[:slashIndex])

	// If we encounter an error.
	if config.RuntimeError != nil {
		config.PrintError(config.RuntimeError.Error())
	}

	// Add the std function to the other side.
	config.LandmarkStdPath = config.LandmarkRootPath + "/std"
	config.LandmarkLibPath = config.LandmarkRootPath + "/lib"
	config.LandmarkUtilPath = config.LandmarkRootPath + "/util"
}

func main() {
	args := os.Args

	//? If there are not up to 2 command line arguments...
	if len(args) < 2 {
		fmt.Println("Invalid use of the compiler. You are required to pass at least one argument to this executable. For more information, type \"lmc help\" to read our documentation on how to use the Landmark compiler.")
		lmk_util.PrintHelp()
		os.Exit(2)
	}

	// The working directory we use.
	config.WorkingDirectory, config.RuntimeError = os.Getwd()

	// If we fail to get the current working directory...
	if config.RuntimeError != nil {
		config.PrintError(config.RuntimeError.Error())
	}

	// Fetch the executable path.
	executablePath := ""
	executablePath, config.RuntimeError = filepath.Abs(args[0])

	// If we fail to get the current working directory...
	if config.RuntimeError != nil {
		config.PrintError(config.RuntimeError.Error())
	}

	// Configure the directories then.
	configureDirectories(executablePath)

	// If we fail to get the current working directory...
	if config.RuntimeError != nil {
		config.PrintError(config.RuntimeError.Error())
	}

	// So now after configuring that, let's extract the necessary information.
	verb := args[1]

	//? If this is a request to view the helping information for this file
	if verb == "build" {
		compiler.BuildPackage(false)
	} else if verb == "install" {
		compiler.BuildPackage(true)
	} else if verb == "help" {
		lmk_util.PrintHelp()
	} else if verb == "version" {
		lmk_util.PrintVersion()
	} else if verb == "clean" {

	} else if verb == "get" {

	} else if verb == "remove" {

	} else if verb == "new" {

	} else {
		config.PrintError(fmt.Sprintf("Invalid compiler verb '%s'", verb))
	}
}

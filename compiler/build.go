package compiler

import (
	"errors"
	"fmt"
	"io/fs"
	"lmc/compiler/emitter"
	"lmc/compiler/parser"
	"lmc/compiler/resolver"
	"lmc/config"
	lmkUtil "lmc/util"
	"os"
	"path/filepath"
	"runtime"
	"strconv"
	"strings"
	"time"
)

type LmkBuildTarget struct {
	total   uint
	current uint
}

var WarningLevel = 2
var ThreadCount = 1

// This is fair enough.
func updateProgressBar(target *LmkBuildTarget) {
	const bars = 50

	// First, we print the building icon.
	fmt.Printf("\r%s  ", "🏗️")

	// If we have not built anything yet...
	if target.current == 0 {
		fmt.Print("\033[37m")
	} else {
		fmt.Print("\033[32m")
	}

	// Now we calculate a match using our total number of bars.
	var current = target.current * bars / target.total
	var other = bars - current

	for i := 0; i < int(current); i++ {
		fmt.Print("▇")
	}

	// Now it is time to print out the white parts of this kini.
	fmt.Print("\033[37m")

	// Now, this is fair.
	for i := 0; i < int(other); i++ {
		fmt.Print("▇")
	}

	// Now, print the closing report.
	fmt.Printf("  %d of %d objects built", target.current, target.total)

	// This is fair enough.
	if target.current == target.total {
		fmt.Println()
	} else {
		// Increment this.
		target.current += 1
	}
}

func buildClangTarget() string {
	target := ""

	if runtime.GOARCH == "amd64" {
		target += "x86_64"
	} else if runtime.GOARCH == "arm" {
		target += "arm"
	} else if runtime.GOARCH == "arm64" {
		target += "arm64"
	}

	//? If this is Linux...
	switch runtime.GOOS {
	case "linux":
		target += "-linux-musl"
	case "windows":
		target += "-windows"
	case "darwin":
		target += "-darwin"
	}

	return target
}

// BuildPackage This function is used to compile Landmark programs using the command line arguments.
func BuildPackage(install bool) {
	args := os.Args[2:]
	timeStart := time.Now().UnixMilli()

	// If they have no arguments.
	if len(args) < 1 {
		fmt.Println("Invalid use of the compiler. You are required to pass at least one argument to this executable. For more information, type \"lmc help\" to read our documentation on how to use the Landmark compiler.")
		lmkUtil.PrintHelp()
		os.Exit(2)
	}

	//? Now, we move around each argument.
	for i := 0; i < len(args); i++ {
		// Fetch the current argument.
		arg := args[i]

		// After that...
		if arg == "--debug" {
			config.DebugMode = true
		} else if arg == "--release" {
			config.DebugMode = false
		} else if strings.HasPrefix(arg, "--path=") {
			config.WorkingDirectory, config.RuntimeError = filepath.Abs(arg[7:])

			// If thee is an error, fail appropriately.
			if config.RuntimeError != nil {
				config.PrintError(config.RuntimeError.Error())
			}
		} else if strings.HasPrefix(arg, "--warn=") {
			// This is fine.
			config.WarningLevel, config.RuntimeError = strconv.Atoi(arg[7:])

			// If thee is an error, fail appropriately.
			if config.RuntimeError != nil {
				config.PrintError(config.RuntimeError.Error())
			}

			// If the warning level is greater than whatever...
			if config.WarningLevel > config.WarningLevelNone {
				config.PrintError(fmt.Sprintf("Invalid warning level '%d'. Expected a number between 0 and 3", config.WarningLevel))
			}
		}
	}

	// Read through the manifest
	config.ReadManifest()

	// The file that represents the main namespace
	var mainFile string

	// The number of lines we have found so far.
	lineCount := uint64(0)

	//? If this is an app...
	if config.PackageManifest.Type == "app" {
		mainFile = config.WorkingDirectory + "/src/main.lmk"
	} else {
		fmt.Printf("Building package of type: %s", config.PackageManifest.Type)
		mainFile = config.WorkingDirectory + "/src/test.lmk"
	}

	//? If this is a private package...
	if config.PackageManifest.Private {
		fmt.Printf("🔒 \033[3mBuilding \"%s\" as a private package.\033[0m\n", config.PackageManifest.PrettyName)
	}

	//? If we are building in debug mode...
	if config.DebugMode {
		fmt.Printf("🪳 \033[3mBuilding version %s of '%s' debug mode.\033[0m\n", config.PackageManifest.Version, config.PackageManifest.Name)
	} else {
		fmt.Printf("🎬 \033[3mBuilding version %s of '%s' release mode.\033[0m\n", config.PackageManifest.Version, config.PackageManifest.Name)
	}

	// First, create the compiler...
	zigCc := config.LandmarkUtilPath + "/zig"
	config.TargetFiles = append(config.TargetFiles, zigCc)
	config.TargetFiles = append(config.TargetFiles, "cc")

	//? Append flags specific to the target mode.
	if config.DebugMode {
		config.TargetFiles = append(config.TargetFiles, "-DNDEBUG")
		config.TargetFiles = append(config.TargetFiles, "-D_GLIBCXX_DEBUG")
	} else {
		config.TargetFiles = append(config.TargetFiles, "-O3")
	}

	// Let's start building the output directory...
	targetOutputDirectory := config.WorkingDirectory + "/build"

	//? If this is an installation
	if install {
		targetOutputDirectory = config.LandmarkRootPath + "/bin"
	} else if config.DebugMode {
		targetOutputDirectory += "/debug"
	} else {
		targetOutputDirectory += "/release"
	}

	// Now, let us create the log file.
	config.RuntimeError = os.MkdirAll(targetOutputDirectory, 0755)

	//? If there is an error and it is not a file exists error.
	if config.RuntimeError != nil && !errors.Is(config.RuntimeError, fs.ErrExist) {
		config.PrintError(config.RuntimeError.Error())
	}

	// Append this correctly.
	executableFile := targetOutputDirectory + "/" + config.PackageManifest.Name

	// This is fair.
	config.TargetFiles = append(config.TargetFiles, "-w")
	config.TargetFiles = append(config.TargetFiles, "-o")
	config.TargetFiles = append(config.TargetFiles, executableFile)
	config.TargetFiles = append(config.TargetFiles, "-I"+config.LandmarkUtilPath+"/lmk_rt/include", "-L"+config.LandmarkUtilPath+"/lmk_rt")
	config.TargetFiles = append(config.TargetFiles, "--target="+buildClangTarget())
	config.TargetFiles = append(config.TargetFiles, "-lrt_lmk."+buildClangTarget())

	//* Now we can start compiling...
	lmkParser := parser.CreateParser()

	// In any case where we panic, we want to make sure that we report the file and line number of the error. Therefore, we defer a function that checks for panics and reports them in a nice way.
	defer func() {
		if r := recover(); r != nil {
			config.PrintWarning(fmt.Sprintf("Compiler died while processing \"%s\" the token '%s'", lmkParser.File, lmkParser.Head().String()))

			if config.PanicOnError == "true" {
				panic(r)
			}

			os.Exit(1)
		}
	}()

	// Now, we parse the main file.
	config.ProgramParser = lmkParser
	lmkParser.Main = mainFile
	lmkParser.Parse(mainFile, true, lmkParser.Manifest.Name+"::"+strings.ReplaceAll(mainFile[len(lmkParser.Root)+1:len(mainFile)-4], string(os.PathSeparator), "::"))

	// Counting the number of artifacts we have built...
	totalNamespaces := len(lmkParser.Namespaces)

	// Now, create the target.
	var target = LmkBuildTarget{
		total:   uint(totalNamespaces),
		current: 1,
	}

	// First, show how much we have skipped if there is anything skipped.
	if lmkParser.GetSkippedFiles() > 0 {
		fmt.Printf("✅ \033[32;3mSkipped %d unchanged files (Building %d files)\033[0m\n", lmkParser.GetSkippedFiles(), target.total)
	}

	//? Now, create the emitter instance.
	if totalNamespaces > 0 {
		lmkResolver := resolver.NewResolver(lmkParser)
		lmkEmitter := emitter.NewEmitter(lmkParser, lmkResolver)

		// Preprocess all namespaces (e.g., handle base implementations)
		lmkResolver.Preprocess()

		// First, resolve the main namespace.
		lmkResolver.ResolveNamespace(lmkEmitter.MainNamespaceNode)

		// Now... print the status of this action.
		for i := 0; i < totalNamespaces; i++ {
			namespace := lmkParser.Namespaces[i]
			lmkEmitter.EmitNamespace(namespace)

			// Update the current progress
			updateProgressBar(&target)
		}
	} else {
		fmt.Printf("✅ \033[32;3mNo files needed to be built for %s\033[0m\n", config.PackageManifest.PrettyName)
	}

	// Now, we push this.
	cCompiler, err := os.StartProcess(zigCc, config.TargetFiles, &os.ProcAttr{
		Dir:   config.LandmarkUtilPath,
		Files: []*os.File{os.Stdin, os.Stdout, os.Stderr},
	})

	//? If there was an error...
	if err != nil {
		// This is fair.
		config.RuntimeError = err

		// This is fair.
		config.PrintError(config.RuntimeError.Error())
		return
	}

	// We wait for this to finish.
	result, err := cCompiler.Wait()

	//? If there was an error...
	if err != nil {
		// This is fair.
		config.RuntimeError = err

		// This is fair.
		config.PrintError(config.RuntimeError.Error())
		return
	}

	if result.ExitCode() != 0 {
		fmt.Printf("\033[33m📢📢📢🚨🚨🚨🪳 Bug Alert:\nIf you are seeing this, the assembler has failed with the status '%d'. Please create an issue and attach a screenshot of the message that the assembler has given. If you cannot attach a screenshot, copy the message. That is fine too.\n\033[0m", result.ExitCode())
	} else {
		// This is fair.
		timeEnd := time.Now().UnixMilli()
		config.RuntimeError = lmkParser.WriteChecksums()
		if config.RuntimeError != nil {
			config.PrintWarning("Failed to write checksums: " + config.RuntimeError.Error())
		}
		fmt.Printf("✅ \033[32;3mBuilt %d of %d files from %s successfully\033[0m (%d LOC in %.3f seconds)\n", totalNamespaces-lmkParser.GetSkippedFiles(), totalNamespaces, config.PackageManifest.PrettyName, lineCount, float32(timeEnd-timeStart)/1000)
	}
}

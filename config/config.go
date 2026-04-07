package config

import (
	"encoding/json"
	"os"
	"strings"
)

var BuildTime string
var BuildVersion string
var PanicOnError string

const WarningLevelLog = 0
const WarningLevelDefault = 1
const WarningLevelProblems = 2
const WarningLevelNone = 3

var WorkingDirectory string
var DebugMode = false
var WarningLevel int = WarningLevelDefault
var PackageManifest LmkPackageManifest
var TargetFiles []string
var RuntimeError error
var LandmarkRootPath string
var LandmarkStdPath string
var LandmarkLibPath string
var LandmarkUtilPath string

// ProgramParser The parser that is currently being used to parse this program. We use this to retrieve, information about the manifest and other stuff like
// that from the parser.
var ProgramParser any

type LmkPackageLicense struct {
	// The name of the license that this project is bound by.
	Name string

	// The file that contains its license.
	File string
}

type LmkCompilerVersion struct {
	// This is the minimum version of the Landmark compiler required to run this program.
	Min uint64

	// This is the maximum version of the Landmark compiler that supports this program without generating
	// any undefined behavior.
	Max uint64
}

type LmkPackageDistro struct {
	// The name of this distribution.
	Name string

	// The dependencies/namespaces to include when building this distro.
	Includes []string

	// The dependencies/namespaces to exclude when building this distro.
	Excludes []string
}

type LmkPackageDependency struct {
	// The name of the dependency
	Name string

	// The version of the dependency
	Version string

	// The version code of the dependency.
	VersionCode uint64

	/// The distribution of the dependency.
	Dist string
}

type LmkPackageManifest struct {
	/*
	  The short and sweet name for the Landmark package. You see, this should be unique to
	  each author because in Landmark, we kind of take the Git route for package control.
	  This implies that the installation of packages looks something like...

	  lmc install the-infinite:test

	  You see, that is because, I wanted flexibility.
	*/
	Name string `json:"name,omitempty"`

	/*
	  The human readable name that this should fly with. What name you want the users and anybody
	  who uses it to see. Kind of.
	*/
	PrettyName string `json:"pretty_name,omitempty"`

	/*
	  The version of the app, as a string. This is not really used for version management behind
	  the scenes. It's only what should be specified when a user tries to pull some version.
	*/
	Version string `json:"version,omitempty"`

	/*
		 What build type is this? You know, this is because of a very important question about
		 how the package should behave. If it is an app, a library, or plugin. A library gets
		 statically compiled into the same executable as the app or library that references it,
		 but a plugin however gets compiled separately and would ship with a separate ELF file that
		 is bundled in the app that would use it.

		 ## When to use what
		 These 3 different types were created for different reasons with different principles guiding
		 them in mind. We would explore each of them individually so you have a better idea of when to
		 and when no to.

		 ### Use an app when:
		 - You want to make something that is an executable end product. Basically, when you are making
		 something that is supposed to directly run in and of itself.

		 ### Use a library when:

		- What you're making is supposed to stand separately from an app (and the resulting executable
		is not really large) by design. Use libraries when its inevitable that everything would be
		muddled up to one big app but you want to handle the code and version management separately.

		### Use a plugin when:
		- What you're making does not heavily depend on a certain version of any of its dependencies.
		Including the standard library. The reason is because when compiling apps statically in
		Landmark, the compiler would use the version of whatever library it detects is common
		between dependencies that the app uses. This is to eliminate the direct possibility of
		breaking something yourself. The best way to circumvent this __unreasonable__ behavior
		would be to close off the entire thing by making it a plugin so you know that while
		running your app, the user experience is guaranteed to be what you intended.

		- You are trying to close off the source code of what you're working on. plugins are always
		published AFTER compilation and publishing the source code is purely optional. You could do
		that be adding the --sources flag to the publish verb.
		```sh
		lmc publish --source
		```

		## Side note
		Libraries and plugins are excellently combined with the private flag if you want this to only
		be available to individuals in the same organization as you. Meaning, that they could still
		use the Landmark compiler to install such dependencies on their computers and work with that
		BUT... it is limited only to the members of your organization. You also should not worry about
		security because the Landmark compiler takes extra measures to make sure that it is impossible
		to retain a package when you are no longer a member of the organization that privately manages
		it. And, even if you do, it would be useless to you because you would not be able to reference
		it.
	*/
	Type string `json:"type,omitempty"`

	/*
	  An unsigned integer representing the exact version code of this package that is being held.
	  This is what the Landmark Compiler uses to manage the current version of the package you are
	  working with. This should be increased by units of 1 so you don't waste numbers in between
	  here and there.
	*/
	VersionCode uint64 `json:"version_code,omitempty"`

	/*
	   A short description of what your package is capable of. This is just included for the
	  fun of it.
	*/
	Description string `json:"description,omitempty"`

	/*
	  The author's name or some social link to the author's profile somewhere. I'd suggest you
	  keep this as the URL of your GitHub, or StackOverflow URL — it could even be something
	  similar.
	*/
	Author string `json:"author,omitempty"`

	/*
	  Is this library or app exclusive to you who created it, and anybody else you to permit
	  to use it?
	*/
	Private bool `json:"private,omitempty"`

	/*
	  The URL of the remote repository of the source code of this package.
	*/
	Repo string `json:"repo,omitempty"`

	/*
	  The URL to some website or remote document that contains the complete description of this
	  package.
	*/
	Docs string `json:"docs,omitempty"`

	/*
	  The kind of LICENSE this thing has.
	*/
	License LmkPackageLicense `json:"license"`

	/*
		The information about the requirements the Landmark Compiler should meet before being able
		to parse, compile, and/or import this package.
	*/
	Lmk LmkCompilerVersion `json:"lmk"`

	/*
	  The list of dependencies for this package.
	*/
	Dependencies []LmkPackageDependency `json:"dependencies,omitempty"`

	/*
	  This is the list of dependencies required to build this project. Basically, these are the dependencies that
	  would never get updated by the compiler. The programmer would need to do that his or herself.
	*/
	DevDependencies []LmkPackageDependency `json:"dev_dependencies,omitempty"`

	/*
	  The different distributions and the namespaces they include or remove from the end
	  result.
	*/
	Dist []LmkPackageDistro `json:"dist,omitempty"`
}

// This is used to retrieve a development dependency using its name.
func (manifest *LmkPackageManifest) GetDependency(name string) *LmkPackageDependency {
	count := len(manifest.Dependencies)

	// Do some magic shit.
	for i := 0; i < count; i += 1 {
		current := manifest.Dependencies[i]

		// Next, check if the current thing is valid. Then, squeeze.
		if current.Name == name {
			return &current
		}
	}

	// Return nil at the end.
	return nil
}

// Used to retrieve a dev dependency using its name.
func (manifest *LmkPackageManifest) GetDevDependency(name string) *LmkPackageDependency {
	count := len(manifest.DevDependencies)

	// Do some magic shit.
	for i := 0; i < count; i += 1 {
		current := manifest.DevDependencies[i]

		// Next, check if the current thing is valid. Then, squeeze.
		if current.Name == name {
			return &current
		}
	}

	// Return nil at the end.
	return nil
}

// Used to read the manifest of the application that is currently being built.
func ReadManifest() {
	// We just do this.
	PackageManifest = *GetManifestUsing(WorkingDirectory)
}

// Used to retrieve the manifest of a given project using a base path that is usually passed to this place.
func GetManifestUsing(path string) *LmkPackageManifest {
	manifest := new(LmkPackageManifest)

	// First, we build the path to the configuration file.
	configFile := path + "/config.json"

	// This is fair enough.
	configData, err := os.ReadFile(configFile)

	// This is fair enough.
	if err != nil {
		// This is fair.
		RuntimeError = err

		// Print this error as something important.
		PrintError(RuntimeError.Error())
	}

	// This is fair.
	RuntimeError = json.Unmarshal(configData, manifest)

	// If this fails...
	if RuntimeError != nil {
		PrintError(RuntimeError.Error())
	}

	// Transform this.
	manifest.Name = strings.ToLower(manifest.Name)

	// Return this manifest.
	return manifest
}

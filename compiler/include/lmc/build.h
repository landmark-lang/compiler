#ifndef LandmarkSDK_Compiler_Build
#define LandmarkSDK_Compiler_Build 1

// Include the Landmark typeset.
#include <lmk/string.h>
#include <lmk/types.h>
#include <lmk/vector.h>
#include <args.h>


/// No warnings at all.
#define LMK_LEVEL_WARNING_NONE			(0)

/// Warn users only about problems that come from their code.
#define LMK_LEVEL_WARNING_DEFAULT		(1)

/// This is the warning level that would warn about your code and internal issues.
#define LMK_LEVEL_WARNING_INTERNAL		(2)

/// This is the warning level that exists just to make the compiler a bitch.
#define LMK_LEVEL_WARNING_PEDANTIC		(3)

/**
 * @since 0.0.1
 * @brief This is the version of the compiler found in a manifest file.
 */
typedef struct __LMK_COMP_VER {
	/// @brief  This is the minimum version of the Landmark compiler required to run this program.
	uint64_t min;

	/// @brief This is the maximum version of the Landmark compiler that supports this program without generating
	/// any undefined behaviour.
	uint64_t max;
}	LmkCompilerVersion;

/**
 * @since 0.0.1
 * @brief This is either a dependency or a developmental dependency. It could be anyone, choose your pick.
 */
typedef struct __LMK_DEPENDENCY {
	/// @brief The name of the dependency
	char* name;

	/// @brief THe version of the dependency
	char* version;

	/// @brief  The version code of the dependency.
	uint64_t versionCode;

	/// The distribution of the dependency.
	char* dist;
}	LmkPackageDependency;

/**
 * @since 0.0.1
 *
 * @brief This is the abstraction of the license to a codebase and is generally useful when writing proprietary or
 * open-source code... I guess.
 */
typedef struct __LMK_LICENSE {
	/// @brief The name of the license that this project is bound by.
	char* name;

	/// @brief The file that contains its license.
	char* file;
}	LmkPackageLicense;

/**
 * @since 0.0.1
 *
 * @brief This is a given distribution of a package using its specified name and whatever. You see, since for
 * whatever reason, a user might want to remove some functionality from a given edition of his or her codebase.
 * You use distros to achieve that.
 */
typedef struct __LMK_DISTRO {
	/// @brief The name of this distribution.
	char* name;

	/// @brief The dependencies/namespaces to include when building this distro.
	LmkVector* includes;

	/// @brief The dependencies/namespaces to exclude when building this distro.
	LmkVector* excludes;
}	LmkPackageDistro;

/**
 * @since 0.0.1
 * @brief This is the 
 */
typedef enum __LMK_PACKAGE_TYPE {
	/**
	 * It is an app when it is supposed to be executable. This is the default specification.
	 */
	App = 2,

	/**
	 * It is  a library when it is supposed to be compiled together with the target executable.
	 */
	Library = 3,

	/**
	 * It is a plugin when it is supposed to be compiled separately and imported dynamically from another app, 
	 * library,  or plugin.
	 */
	Plugin =  5,


	/**
	 * A pretty invalid package type was specified.
	 */
	Unknown = 99
}	LmkPackageType;

/**
 * @since 0.0.1
 * @brief This is the abstraction of a manifest for a package 
 */
typedef struct __LMK_PACKAGE_MANIFEST {
	/**
	  The short and sweet name for the Landmark package. You see, this should be unique to 
	  each author because in Landmark, we kind of take the Git route for package control.
	  This implies that the installation of packages looks something like...
	
	  lmc install the-infinite:test
	
	  You see, that is because, I wanted flexibility. 
	 */
	char* name;

	/**
	 The human readable name that this should fly with. What name you want the users and anybody
	 who uses it to see. Kind of.
	 */
	char* prettyName;

	/**
	 The version of the app, as a string. This is not really used for version management behind
	 the scenes. It's only what should be specified when a user tries to pull some version.
	 */
	char* version;

	/**
	 What build type is this? You know, this is because of a very important question about
	 how the package should behave. If it is an app, a library, or plugin. A library gets
	 statically compiled into the same executable as the app or library that references it
	 but a plugin however gets compiled separately and would ship with a separate ELF file that
	 is bundled in the app that would use it.

	 ## When to use what
	 These 3 different types were created for different reasons with different principles guiding
	 them in mind. We would explore each of them individually so you have a better idea of when to
	 and when no to.
 
	 ### Use an app when:
	 - You want to make something that is a runnable end product. Basically, when you are making 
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
	LmkPackageType buildType;

	/**
	 An unsigned integer representing the exact version code of this package that is being held.
	 This is what the Landmark Compiler uses to manage the current version of the package you are
	 working with. This should be increased by units of 1 so you don't waste numbers in between
	 here and there.
	 */
	uint64_t versionCode;

	/**
	  A short description of what your package is capable of. This is just included for the
	 fun of it. 
	 */
	char* description;

	/**
	 The author's name or some social link to the author's profile somewhere. I'd suggest you
	 keep this as the URL of your GitHub, or StackOverflow URL — it could even be something
	 similar.
	 */
	char* author;

	/**
	 Is this library or app exclusive to you who created it, and anybody else you to permit
	 to use it? 
	 */
	boolean private;

	/**
	  Is this a native package or is it cross-compiled? This is not used in version 0.0.1 because there is no
	  assembler yet available for landmark.
	 */
	boolean native;

	/**
	 * Should the source code of this library be encrypted before publishing it?  
	 */
	boolean encrypted;

	/**
	 The relative path to the entry file of this application. For applications, this should be
	 the file that contains the

	 ```lmk
	 internal function main(args: array<string>) {
		// Do something.
	 }
	 ```
	 function.
	 */
	char* entry;

	/**
	 The URL of the remote repository of the source code of this package.
	 */
	char* repo;

	/**
	 The URL to some website or remote document that contains the complete description of this
	 package.
	 */
	char* docs;

	/**
	 The kind of LICENSE this thing has.
	 */
	LmkPackageLicense license;

	/**
	The information about the requirements the Landmark Compiler should meet before being able
	to parse, compile, and/or import this package.
	*/
	LmkCompilerVersion lmk;

	/**
	 The list of dependencies for this package.
	 */
	LmkVector* dependencies;

	/**
	  This is the list of dependencies required to build this project. Basically, these are the dependencies that
	  would never get updated by the compiler. The programmer would need to do that his or herself.
	 */
	LmkVector* devDependencies;

	/**
	 The different distributions and the namespaces they include or remove from the end
	 result.
	 */
	LmkVector* dist;
}	LmkPackageManifest;

/**
 * @since 0.0.1
 * @brief This is the runtime representation of the compiler and it is used to keep track of the flags or arguments
 * used to startup the compiler and all of its other variables.
 */
typedef struct __LMK_COMPILER_RUNTIME {
	/// @brief Is the compiler running in debug mode?
	boolean debug;

	/// @brief The path the compiler is currently working inside of.
	LmkString* workingDirectory;

	/// @brief The manifest file of the package we are currently compiling.
	LmkPackageManifest* manifest;

	/// @brief the level of warnings that we are allowed to start printing from.
	uint8_t warningLevel;

	/// @brief This is how much optimisation was added as a compiler flag.
	uint8_t optimisationLevel;

	/// @brief The number of threads to use to compile the package.
	uint16_t threads;
}	LmkCompiler;


/**
 * @since 0.0.1
 * @brief This is the compiler that is currently running in real time. Using this as context, we advance and that is
 * it.
 */
extern LmkCompiler* __compiler;

/**
 * @since 0.0.1
 * @brief This is used to compiler the entire package using the arguments and flags that have been passed to the 
 * compiler.
 * 
 * @param root Is this the package that we are building as a whole? When this is false, it means that this is an attempt
 * to build a library on behalf of the main app or library.
 */
void lmk_compilePackage(boolean root);

/**
 * @since 0.0.1
 * @brief This is used to parse the manifest of a given project directory by using just the path to its source
 * directory.
 *
 * @param path The root directory of the Landmark project to consider.
 * @return LmkPackageManifest* 
 */
LmkPackageManifest* lmk_manifest_parse(char* path);

/**
 * @since 0.0.1
 * @brief This function is used to deallocate a package manifest when it is no longer needed so it should be
 * eradicated. This function would deallocate everything that the package manifest is holding on to so it is 
 * advised for anything that is required or still in use to be undefined and kept outside of the manifest
 * declaration
 * 
 * @param this The manifest to deallocate.
 */
void lmk_manifest_dealloc(LmkPackageManifest* this);

#endif // !LandmarkSDK_Compiler_Build
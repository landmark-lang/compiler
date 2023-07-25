//! # The Manifest Handler
//! This plugin contains all functions and code necessary for reading the values of from a
//! project's manifest 'config.json' file and parsing them into memory. 
//! 
//! 

use std::{fs::File, io::{self, BufReader, Result}, process::exit};
use serde_json::{self, Value};

use crate::consts::VERSION_CODE;

#[derive(Clone)]
pub struct CompilerVersion {
	pub min: u64,
	pub max: u64
}

impl From<&serde_json::Map<String, Value>> for CompilerVersion {
    fn from(value: &serde_json::Map<String, Value>) -> Self {
        let mut min = 1u64;
		let mut max = 1u64;

		// To parse the license type
		match value.get("min") {
			Some(value) => {
				if !value.is_u64() {
					error_incorrect_field("min", "lmk", "a positive number denoting a version code");
				}

				// Now, we can parse this guy
				min = value.as_u64().unwrap();
			},

			None => {
				error_unfound_parameter("min", "lmk", "a positive number denoting a version code");
			}
		}

		// To parse the License file.
		match value.get("max") {
			Some(value) => {
				if !value.is_u64() {
					error_incorrect_field("max", "lmk", "a positive number denoting a version code");
				}

				// Now, we can parse this guy
				max = value.as_u64().unwrap();
			},

			None => {
				error_unfound_parameter("max", "lmk", "a positive number denoting a version code");
			}
		}

		CompilerVersion { min, max }
    }
}


#[derive(Clone)]
pub struct Dependency {
	pub name: String,
	pub version: String,
	pub version_code: u64,
	pub dist: String
}

impl From<(&String, &Value)> for Dependency {
    fn from(dependency: (&String, &Value)) -> Self {
		// So, we are doing it like this...
		let name = dependency.0.as_str();
		let body = dependency.1.as_object();
		let mut version: String = String::new();
		let mut version_code: u64 = u64::MAX;
		let mut dist: String = String::new();

		match body {
			Some(body) => {
				match body.get("version") { // If version is set...
					Some(value) => {
						if !value.is_string() {
							error_incorrect_field("version", "dependencies", "a string");	
						}

						version.push_str(value.as_str().unwrap());
					},

					None => {
						println!("⚠️  Didn't find any version included for the dependency '{}'. Using the version code, else defaulting to installed or latest version.", name);
						version.push_str("?"); // We just do this.
					}
				}

				match body.get("versionCode") {
					Some(value) => {
						if !value.is_u64() {
							error_incorrect_field("versionCode", "dependencies", "a positive integer");
						}

						version_code = value.as_u64().unwrap();
					},

					None => {
						println!("⚠️  Didn't find any version code included for the dependency '{}'. Using the version alias, else defaulting to installed or latest version.", name);
					}
				}

				match body.get("dist") {
					Some(value) => {
						if !value.is_string() {
							error_incorrect_field("dist", "dependencies", "a string");		
						}

						version.push_str(value.as_str().unwrap());
					},

					None => {
						println!("⚠️  Didn't find any version code included for the dependency '{}'. Defaulting to 'full'.", name);
					}
				}
			},

			None => {
				version.push_str("?");
				dist.push_str("full");
			}
		}

		Dependency { name: String::from(name) , version: String::from(version), version_code, dist }
    }
}


#[derive(Clone)]
pub struct License {
	pub name: String,
	pub file: String
}

impl From<&serde_json::Map<String, Value>> for License {
    fn from(value: &serde_json::Map<String, Value>) -> Self {
        let mut file = "NONE";
		let mut name = "NONE";

		// To parse the license type
		match value.get("type") {
			Some(value) => {
				if !value.is_string() {
					error_incorrect_field("type", "license", "a string denoting the name of your license. An example would be 'MIT', or 'GPL'");
				}

				// Now, we can parse this guy
				name = value.as_str().unwrap();
			},

			None => {
				error_unfound_parameter("type", "license", "a string denoting the name of your license. An example would be 'MIT', or 'GPL'");
			}
		}

		// To parse the License file.
		match value.get("file") {
			Some(value) => {
				if !value.is_string() {
					error_incorrect_field("file", "license", "a string denoting the name of your license. An example would be 'MIT', or 'GPL'");
				}

				// Now, we can parse this guy
				file = value.as_str().unwrap();
			},

			None => {
				error_unfound_parameter("file", "license", "a string denoting the name of your license. An example would be 'MIT', or 'GPL'");
			}
		}

		License { name: String::from(name), file: String::from(file) }
    }
}


#[derive(Clone)]
pub struct Distro {
	pub name: String,
	pub source: String,
	pub excludes: Vec<String>,
	pub includes: Vec<String>
}

impl From<(&String,&Value)> for Distro {
    fn from(value: (&String,&Value)) -> Self {
		let name = value.0.as_str();
		let body = value.1.as_object();
		let mut source = String::new();
		let mut includes = Vec::<String>::new();
		let mut excludes = Vec::<String>::new();

		if body.is_none() {
			error_incorrect_field("name", "dist", "a JSON object representing this distribution of the object.");
		}

		// Now, we unwrap the body of this distribution.
		let body = body.unwrap();

		// This distribution is supposed to come from here.
		match body.get("source") {
			Some(value) => {
				if !value.is_string() {
					error_incorrect_field("source", "dist", "'self' or a package ID");
				}

				// Concatenate this to the source string.
				source.push_str(value.as_str().unwrap());
			},

			None => {
				// For now, we don't do anything if the source directory is missing or not.
				println!("⚠️  Didn't find any source included for the distribution '{}'. Defaulting to 'self'.", name);
			}
		}

		// This distribution if supposed to include which dependencies either declared in this 
		// file or not.
		match body.get("include") {
			Some(value) => {
				if !value.is_array() {
					error_incorrect_field("include", "dist", "a JSON array");
				}

				for param in value.as_array().unwrap() {
					if !param.is_string() {
						println!("\n🚫 Expected to find a package ID for the include directive for the distribution with name '{}'\n", name);
					}

					// Push this particular distribution inclusion.
					includes.push(String::from(param.as_str().unwrap()));
				}
			},

			// We do not usually expect this to be there... you know?
			None => {}
		}

		// This distribution is supposed to remove which dependencies or namespaces either 
		// declared here or not
		match body.get("exclude") {
			Some(value) => {
				if !value.is_array() {
					error_incorrect_field("exclude", "dist", "a JSON array");
				}

				for param in value.as_array().unwrap() {
					if !param.is_string() {
						println!("\n🚫 Expected to find a package ID, file path, or namespace ID for the exclude directive for the distribution with name '{}'\n", name);
					}

					// Push this particular distribution inclusion.
					excludes.push(String::from(param.as_str().unwrap()));
				}
			},

			None => {
				// For now, we don't do anything if the source directory is missing or not.
				println!("⚠️  Didn't find any exclude directive for the distribution '{}'. Defaulting to an empty array.", name);
			}
		}

		Distro { name: String::from(name), source, excludes, includes }
    }
} 


#[derive(PartialEq, Eq, Clone)]
pub enum LmkPackageType {
	/**
	  It is an app when it is supposed to be executable.
	 */
	App = 2,

	/**
	  It is  a library when it is supposed to be compiled together with the target
	  executable.
	 */
	Library = 3,

	/**
	  It is a plugin when it is supposed to be compiled separately and imported dynamically
	   from another app, library,  or plugin.
	 */
	Plugin =  5,


	/**
	 A pretty invalid type was specified.
	 */
	Unknown = 99
}

impl From<&str> for LmkPackageType {
    fn from(value: &str) -> Self {
        match value {
			"app" => {
				LmkPackageType::App
			},

			"lib" | "library" => {
				LmkPackageType::Library
			},

			"mod" | "plugin" => {
				LmkPackageType::Plugin
			},

			_ => {
				error_incorrect_type("type", "'app', 'library', or 'plugin'");
				LmkPackageType::Unknown
			}
		}
    }
}

/**
  Abstract structure representing the hierarchy and layout of a Landmark Manifest file.
  Taking, all possible values into account.
 */
pub struct LmkManifest {
	/**
	  The short and sweet name for the Landmark package. You see, this should be unique to 
	  each author because in Landmark, we kind of take the Git route for package control.
	  This implies that the installation of packages looks something like...

	  ```sh
	  lmc install the-infinite:test
	  ``` 

	  You see, that is because, I wanted flexibility.
	 */
	pub name: String,

	/**
	 The human readable name that this should fly with. What name you want the users and anybody
	 who uses it to see. Kind of.
	 */
	pub pretty_name: String,

	/**
	 The version of the app, as a string. This is not really used for version management behind
	 the scenes. It's only what should be specified when a user tries to pull some version.
	 */
	pub version: String,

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
	pub build_type: LmkPackageType,

	/**
	 An unsigned integer representing the exact version code of this package that is being held.
	 This is what the Landmark Compiler uses to manage the current version of the package you are
	 working with. This should be increased by units of 1 so you don't waste numbers in between
	 here and there.
	 */
	pub version_code: u64,

	/**
	  A short description of what your package is capable of. This is just included for the
	 fun of it. 
	 */
	pub description: String,

	/**
	The author's name or some social link to the author's profile somewhere. I'd suggest you
	 keep this as the URL of your GitHub, or StackOverflow URL — it could even be something
	 similar.
	 */
	pub author: String,

	/**
	 Is this library or app exclusive to you who created it, and anybody else you to permit
	 to use it? 
	 */
	pub private: bool,

	/**
	 * Should the source code of this library be encrypted before publishing it?  
	 */
	pub encrypted: bool,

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
	pub entry: String,

	/**
	 The URL of the remote repository of the source code of this package.
	 */
	pub repo: String,

	/**
	 The URL to some website or remote document that contains the complete description of this
	 package.
	 */
	pub docs: String,

	/**
	 The kind of LICENSE this thing has.
	 */
	pub license: License,

	/**
	The information about the requirements the Landmark Compiler should meet before being able
	to parse, compile, and/or import this package.
	*/
	pub lmk: CompilerVersion,

	/**
	 The list of dependencies for this package.
	 */
	pub dependencies: Vec<Dependency>,

	/**
	 The different distributions and the namespaces they include or remove from the end
	 result.
	 */
	pub dist: Vec<Distro>,
}

impl LmkManifest {
	pub fn get_dependency(&self, name: &str) -> Option<Dependency> {
		let size = self.dependencies.len();
		let mut i = 0;

		while i < size  {
			let single = self.dependencies[i].clone();
			if single.name == name {
				return Some(single);
			}
			i += 1;
		}
		
		None
	}
}

impl Clone for LmkManifest {
    fn clone(&self) -> Self {
        Self { 
			name: self.name.clone(), 
			pretty_name: self.pretty_name.clone(),
			version: self.version.clone(),
			build_type: self.build_type.clone(),
			version_code: self.version_code.clone(),
			description: self.description.clone(),
			author: self.author.clone(),
			private: self.private.clone(),
			encrypted: self.encrypted.clone(),
			entry: self.entry.clone(),
			repo: self.repo.clone(),
			docs: self.docs.clone(), 
			license: self.license.clone(),
			lmk: self.lmk.clone(),
			dependencies: self.dependencies.clone(),
			dist: self.dist.clone()
		}
    }
}

impl LmkManifest {
	fn build(name: String, pretty_name: String, version: String, version_code: u64,
		build_type: LmkPackageType, description: String, author: String, private: bool,
		encrypted: bool, entry: String, repo: String, docs: String, 
		license: License, dependencies: Vec<Dependency>, lmk: CompilerVersion, dist: Vec<Distro>
	) -> Self {
		LmkManifest { 
			name, 
			pretty_name,
			version,
			build_type,
			version_code,
			description,
			author,
			private,
			encrypted,
			entry,
			repo,
			docs,
			license,
			lmk,
			dependencies,
			dist,
		}
	}
}

fn error_incorrect_type(field: &str, expected: &str) {
	println!("\n🚫 Incorrect value for the '{}' field in the configuration manifest. Expected {}.\n For more information, check the Landmark manifest documentation at https://lmk.nemesysng.com/docs/config_json", field, expected);
	exit(1);
}

fn error_incorrect_field(value: &str, field: &str, expected: &str) {
	println!("\n🚫 Incorrect value for '{}' in the field '{}' in the configuration manifest. Expected {}.\n For more information, check the Landmark manifest documentation at https://lmk.nemesysng.com/docs/config_json", value, field, expected);
	exit(1);
}

fn error_unfound_parameter(value: &str, field: &str, expected: &str) {
	println!("\n🚫 Could not find a mapping for '{}' in the field '{}' in the configuration manifest. Expects a value {}.\n For more information, check the Landmark manifest documentation at https://lmk.nemesysng.com/docs/config_json", value, field, expected);
	exit(1);
}

fn error_unfound_necessity(value: &str) {
	println!("⛔ Could not find the necessary manifest parameter '{}'. For more information, check the Landmark manifest documentation at https://lmk.nemesysng.com/docs/config_json", value);
	exit(1);
}

impl From<Value> for LmkManifest {
    fn from(value: Value) -> Self {
		// First, define the mandatory fields...
        let mut name: String = String::new();
		let mut version: String = String::new();
		let mut version_code: u64 = 1;
		let mut entry: String = String::new();
		let mut build_type: LmkPackageType = LmkPackageType::App;
		let mut dependencies: Vec<Dependency> = Vec::new();
		let mut dev_dependencies: Vec<Dependency> = Vec::new();
		let mut author: String = String::new();
		let mut dist: Vec<Distro> = Vec::new();

		// Now, for the optional fields.
		let mut pretty_name: String = String::new();
		let mut description: String = String::new();
		let mut private: bool = false;
		let mut encrypted: bool = false;
		let mut repo: String = String::new();
		let mut docs: String = String::new();
		let mut license: License = License { name: String::from("NONE"), file: String::from("NONE") };
		let mut lmk: CompilerVersion = CompilerVersion { min: 1, max: VERSION_CODE };

		// First, we retrieve the value as an object
		let value = value.as_object().unwrap();

		/* To parse the necessary manifest attributes */

		// Parsing the name
		match value.get("name") {
			Some(value) => {
				if !value.is_string() {
					error_incorrect_type("name", "a string that is a valid package name");
				}

				name.push_str(value.as_str().unwrap());
			},

			None => {
				error_unfound_necessity("name");
			}
		}

		// Parsing the version string...
		match value.get("version") {
			Some(value) => {
				if !value.is_string() {
					error_incorrect_type("version", "a string that denotes a version literal");
				}

				version.push_str(value.as_str().unwrap());
			},

			None => {
				error_unfound_necessity("version");
			}
		}

		// Parsing the version code.
		match value.get("versionCode") {
			Some(value) => {
				if !value.is_u64() {
					error_incorrect_type("versionCode", "a positive integer that denotes a version code");
				}

				version_code = value.as_u64().unwrap();
			},

			None => {
				error_unfound_necessity("versionCode");
			}
		}

		// Now, to parse the package type
		match value.get("type") {
			Some(value) => {
				if !value.is_string() {
					error_incorrect_type("type", "'app', 'library', or 'plugin'");
				}

				// Yeah... fetch this.
				build_type = LmkPackageType::from(value.as_str().unwrap());
			},

			None => {
				error_unfound_necessity("type");
			}
		}

		// Now, to parse the entry file inside the
		match value.get("entry") {
			Some(value) => {
				if !value.is_string() {
					error_incorrect_type("entry", "a string that denotes the path to the main namespace");
				}

				entry.push_str(value.as_str().unwrap());
			},

			None => {
				error_unfound_necessity("entry");
			}
		}

		// Now, to parse the author of this package
		match value.get("author") {
			Some(value) => {
				if !value.is_string() {
					error_incorrect_type("author", "a string that denotes something unique to the author. We recommend an email address, or a social link");
				}

				author.push_str(value.as_str().unwrap());
			},

			None => {
				error_unfound_necessity("author");
			}
		}

		// Now for parsing dependencies.
		match value.get("dependencies") {
			Some(value) => {
				if !value.is_object() {
					error_incorrect_type("dependencies", "a JSON object that organizes your dependencies");
				}

				let dependency_map =  value.as_object().unwrap();

				for dependency in dependency_map {
					// Now for each iteration of this...
					let dependency = Dependency::from(dependency);

					// Now, add this to the list of dependencies.
					dependencies.push(dependency);
				}
			},

			None => {
				error_unfound_necessity("dependencies");
			}
		}

		// Now for parsing dependencies.
		match value.get("dev") {
			Some(value) => {
				if !value.is_object() {
					error_incorrect_type("dev", "a JSON object that organizes developmental dependencies.");
				}

				let dependency_map =  value.as_object().unwrap();

				for dependency in dependency_map {
					// Now for each iteration of this...
					let dependency = Dependency::from(dependency);

					// Now, add this to the list of dependencies.
					dev_dependencies.push(dependency);
				}
			},

			None => {
				error_unfound_necessity("dev");
			}
		}

		// Now for parsing distributions
		match value.get("dist") {
			Some(value) => {
				if !value.is_object() {
					error_incorrect_type("dist", "a JSON object that organizes all distributions of your package");
				}

				// We use this to check for when we have found the full build spec
				let mut found_full = false;
				
				// The distributions map
				let dist_map = value.as_object().unwrap();

				// Iterate over each distribution we have.
				for distro in dist_map {
					// Now for each iteration of this...
					let distro = Distro::from(distro);

					if distro.name == "full" {
						found_full = true;
					}

					// Now, add this to the list of distributions.
					dist.push(distro);
				}

				// If we did not find the FULL distribution....
				if !found_full {
					println!("\n⛔  Could not find mandatory distribution 'full' in distributions manifest. Please, include it.");
				}
			},

			None => {
				error_unfound_necessity("dist");
			}
		}


		/* Now to parse the optional parameters. */

		// To parse the prettified name.
		match value.get("prettyName") {
			Some(value) => {
				if !value.is_string() {
					error_incorrect_type("prettyName", "a string");
				}

				// Bind this value.
				pretty_name.push_str(value.as_str().unwrap());
			},

			// If it is not there... we really don't care.
			None => {}
		}

		// To parse the package description
		match value.get("description") {
			Some(value) => {
				if !value.is_string() {
					error_incorrect_type("description", "a string");
				}

				// Now, push save the description of the manifest parser to memory.
				description.push_str(value.as_str().unwrap());
			},

			// If it is not there... we really don't care.
			None => {}
		}

		// To parse the package clearance level
		match value.get("private") {
			Some(value) => {
				if !value.is_boolean() {
					error_incorrect_type("private", "a boolean value");
				}

				// Now, we set the visibility levels... nice! 
				private = value.as_bool().unwrap();
			},

			// If it is not there... we really don't care.
			None => {}
		}

		// To parse the package security measures.
		match value.get("encrypted") {
			Some(value) => {
				if !value.is_boolean() {
					error_incorrect_type("encrypted", "a boolean value");
				}

				// Now, is this encrypted?
				encrypted =  value.as_bool().unwrap();
			},

			// If it is not there... we really don't are.
			None => {}
		}

		// To parse the package repository
		match value.get("repo") {
			Some(value) => {
				if !value.is_string() {
					error_incorrect_type("repo", "a string that denotes a URL");
				}

				// Now, push save the description of the manifest parser to memory.
				repo.push_str(value.as_str().unwrap());
			},

			// If it is not there... we really don't care.
			None => {}
		}

		// To parse the documentation URL
		match value.get("docs") {
			Some(value) => {
				if !value.is_string() {
					error_incorrect_type("docs", "a string that denotes a URL");
				}

				// Now, push save the description of the manifest parser to memory.
				docs.push_str(value.as_str().unwrap());
			},

			// If it is not there... we really don't care.
			None => {}
		}

		// To parse the prettified name.
		match value.get("license") {
			Some(value) => {
				if !value.is_object() {
					error_incorrect_type("license", "a JSON object that contains licensing information for this package");
				}

				// Now, we fetched the license as an object.
				license = License::from(value.as_object().unwrap());
			},

			// If it is not there... we really don't care.
			None => {}
		}

		// To parse the prettified name.
		match value.get("lmk") {
			Some(value) => {
				if !value.is_object() {
					error_incorrect_type("lmk", "a JSON object that contains information about the SDK required to build or run the package.");
				}

				// Now, we fetched the license as an object.
				lmk = CompilerVersion::from(value.as_object().unwrap());
			},

			// If it is not there... we really don't care.
			None => {}
		}

		return LmkManifest::build(
			name, pretty_name, version, version_code,
			build_type, description, author, private, 
			encrypted, entry, repo, docs,
			license, dependencies, lmk, dist);
    }
}

pub fn read_manifest(manifest: File) -> Result<LmkManifest> {
	let reader = BufReader::new(manifest);

	match serde_json::from_reader::<BufReader<File>, Value>(reader) {
		Ok(result) => {
			// If this was fine...
			Ok(LmkManifest::from(result))
		},

		Err(error) => {
			Err(io::Error::from(error))
		}
	}
}
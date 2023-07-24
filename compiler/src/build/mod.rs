/*!
# The Build Generator
This is basically the module that contains all of the logic for generating executable 
LMIA files from input LMK files. This handles all of the packaging, debug build 
optimizations and release build optimizations.
*/

use std::{path::Path, io, fs::File};

mod manifest;

pub mod package;
mod lexer;
mod parser;
mod emit;
mod debug;
mod release;

/**
This is the function that is used to build an entire project source directory using
*/
pub fn build_project(root: &str, debug: bool) -> io::Result<()> {
	let path = Path::new(root);

	// Okay, so the path exists.
	if path.exists() && path.is_dir() {
		println!("😄 Found build directory.");
	}

	else {
		return Err(io::Error::new(
			io::ErrorKind::NotFound,
			"😥 Could not find the project root directory that was specified."
		));
	}

	let path = Path::new(root);

	// Now, if we are building in debug mode, we generate the debug mode ASTs
	// Kind of.
	let manifest_file = path.join("config.json");

	// If we cannot find the manifest file...
	if !manifest_file.exists() || !manifest_file.is_file() {
		return Err(io::Error::new(
			io::ErrorKind::NotFound, 
			"😥 Could not find a valid 'config.json' manifest file inside the project's root directory."
		));
	}

	// 
	match manifest::read_manifest(File::open(manifest_file.clone())?) {
		Ok(manifest) => {
			let entry_point = path.join("src").join(manifest.entry.as_str());

			if !entry_point.exists() || !entry_point.is_file() {
				return Err(io::Error::new(
					io::ErrorKind::NotFound, 
					"😥 Could not find the specified entry point inside the root directory."
				));
			}

			// If we made it this far, check if the configuration is debug or release.
			if debug {
				println!("🪳 Building the package in debug mode '{}' with '{}' as the entry point.", manifest.name, manifest.entry);
				return debug::debug_build(path.join("src").canonicalize().unwrap().to_str().unwrap(), entry_point, manifest);
			}

			else {
				println!("🎬 Building the package in release mode '{}' with '{}' as the entry point.", manifest.name, manifest.entry);
				return release::release_build(path.join("src").canonicalize().unwrap().to_str().unwrap(), entry_point, manifest);
			}
		},

		Err(error) => {
			let mut report = String::from("❌  Unable to parse manifest: ");
			report += error.to_string().as_str();

			return Err(io::Error::new(
				error.kind(),
				report
			));
		}
	}
}

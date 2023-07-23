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

	// If we made it this far, check if the configuration is debug or release.
	if !debug {
		println!("🎬 Building in release mode...");
	}

	else {
		println!("🪳 Building in debug mode...")
	}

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
	match manifest::read_manifest(File::open(manifest_file)?) {
		Ok(manifest) => {
			let entry_point = path.join(manifest.entry.as_str());

			if !entry_point.exists() || !entry_point.is_file() {
				return Err(io::Error::new(
					io::ErrorKind::NotFound, 
					"😥 Could not find the specified entry point inside the root directory."
				));
			}

			// We can proceed with using the manifest file.
			println!("♾️  Building the package {} with {} as the entry point.", manifest.name, manifest.entry);

			// Now, we read the main file and parse it as a namespace.
			match lexer::tokenize_stream(File::open(entry_point)?) {
				Ok(tokens) => {
					// So... now we have tokens we can give to the parser. That is excellent.
					
				},

				Err(error) => {
					return Err(error);
				}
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

	Ok(())
}

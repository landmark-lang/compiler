/*!
# The Build Generator
This is basically the module that contains all of the logic for generating executable 
LMIA files from input LMK files. This handles all of the packaging, debug build 
optimizations and release build optimizations.
*/

use std::{path::Path, io, fs::File};

use crate::consts::manifest;

pub mod package;
mod debug;
mod release;

/**
This is the function that is used to build an entire project source directory using
*/
pub fn build_project(root: &str, debug: bool) -> io::Result<()> {
	let path = Path::new(root);

	// Okay, so the path exists.
	if path.exists() {
		println!("[🗸] Found build directory.");
	}

	else {
		return Err(io::Error::new(
			io::ErrorKind::NotFound, 
			"Could not find the project root directory that was specified."
		));
	}

	// If we made it this far, check if the configuration is debug or release.
	if !debug {
		println!("[🎬] Building in release mode...");
	}

	else {
		println!("[🪳] Building in debug mode...")
	}

	// Now, if we are building in debug mode, we generate the debug mode ASTs
	// Kind of.
	let manifest_file = path.join("config.json");

	// If we cannot find the manifest file...
	if !manifest_file.exists() || !manifest_file.is_file() {
		return Err(io::Error::new(
			io::ErrorKind::NotFound, 
			"Could not find a valid 'config.json' manifest file inside the project's root directory."
		));
	}

	// 
	manifest::read_manifest(File::open(manifest_file)?);

	return Ok(());
}

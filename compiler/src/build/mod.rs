/*!
# The Build Generator
This is basically the module that contains all of the logic for generating executable 
LMIA files from input LMK files. This handles all of the packaging, debug build 
optimizations and release build optimizations.
*/

use std::{path::Path, io, fs::File};

use crate::build::parser::LmkParser;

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
	if debug {
		println!("🪳 Building in debug mode...");
		return debug::debug_build(root);
	}

	else {
		println!("🎬 Building in release mode...");
		return release::release_build(root);
	}
}

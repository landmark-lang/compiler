/*!
# The Debug Builder
This is the module that handles the creation of the debug builds of Landmark projects.
Debug builds generally tend to have more symbolic information that would help when
debugging but Landmark takes it over the top and to the next level by generating a file  
called the `bookmark`. This `bookmark` file is a file that maps the instruction pointers
of each instruction in the [app.lmia](https://lmk.nemesysng.com/docs/app_lmia) file to
its equivalent line number, start, and end inside the source code. This bookmark file
however starts with a checksum of all the source files. If any file is changed and its
checksum altered, the debugger would recompile that entire file and then inject it to
the region it occupies in the `app.lmia` file. Bothersome, right?
*/
use std::{io, path::Path, fs::File};

use crate::{build::{lexer, parser, emit}, util::console::lmk_print_error};

pub fn debug_build(root: &str) -> io::Result<()> {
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
	match super::manifest::read_manifest(File::open(manifest_file)?) {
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
			match lexer::tokenize_stream(entry_point.clone()) {
				Ok(tokens) => {
					let mut parser = parser::LmkParser::new(tokens, entry_point.clone());
					let main_ast = parser.parse("main");

					if main_ast.is_err() {
						lmk_print_error(entry_point.to_str().unwrap_or(""), "Unable to parse the file", 1, 1);
					}

					else {
						let main_ast = main_ast.unwrap();
						 // Unwrap this.
					}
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
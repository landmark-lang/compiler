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
use std::io;
use std::path::PathBuf;

use crate::{build::{lexer, parser, emit}, util::console::lmk_print_error};

use super::manifest::LmkManifest;

pub fn debug_build(root: &str, entry_point: PathBuf, manifest_file: LmkManifest) -> io::Result<()> {
	// Now, we read the main file and parse it as a namespace.
	match lexer::tokenize_stream(entry_point.clone()) {
		Ok(tokens) => {
			// So... now we have tokens we can give to the parser. That is excellent.
			let mut parser = parser::LmkParser::new(tokens, entry_point.clone());
			
			// Next, include all necessary dependencies behind the scenes.
			parser.preprocess_include_std(manifest_file.clone());

			// Now parse the main namespace.
			let main_ast = parser.parse(&format!("{}::main", manifest_file.name), root, manifest_file);

			if main_ast.is_err() {
				lmk_print_error(entry_point.to_str().unwrap_or(""), "Unable to parse the file", 1, 1);
			}

			else {
				let main_ast = main_ast.unwrap(); // Unwrap this.
				println!("{}", main_ast.to_string());
			}
		},

		Err(error) => {
			return Err(error);
		}
	}

	Ok(())
}
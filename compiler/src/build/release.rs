/*!
# The Release Builder
This is the module that handles the creation of production ready packages for Landmark
apps. It performs all the necessary optimizations like tree shaking to the AST before 
it the sends the finalized AST to The Build Packager so that it would write the 
`app.lmia` file. 
*/

use std::{io, path::PathBuf};

use crate::{build::{lexer, parser, emit}, util::console::lmk_print_error};

use super::manifest::LmkManifest;

pub fn release_build(root: &str, entry_point: PathBuf, manifest_file: LmkManifest) -> io::Result<()> {
	// Now, we read the main file and parse it as a namespace.
	match lexer::tokenize_stream(entry_point.clone()) {
		Ok(tokens) => {
			// So... now we have tokens we can give to the parser. That is excellent.
			let mut parser = parser::LmkParser::new(tokens, entry_point.clone());

			// Next, include all necessary dependencies behind the scenes.
			parser.preprocess_include_std(manifest_file.clone());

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
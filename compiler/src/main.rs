// Keeping the features up top
#![feature(iter_advance_by)]
#![allow(unused_assignments)]

// Imports at about here.
use std::env::{ self, current_dir };

use consts::error::{CompilerError, CompilationResult};

// Local imports at about here.
pub mod build;
pub mod consts;
pub mod create;
pub mod emit;
pub mod help;
pub mod lexer;
pub mod parser;


fn handle_args() -> CompilationResult {
	let args: Vec<String> = env::args().collect();

	// First thing to do is to check all the arguments the compiler was passed.
	let verb_raw = &args[1];
	let verb = verb_raw.as_str();

	// Now, let us inspect the command verb.
	match verb {
		consts::verb::BUILD 	=> {
			// So, we first retrieve the current working directory.
			let cwd = current_dir()?;
			let o_pwd = cwd.as_path().to_str();
			let pwd = o_pwd.unwrap();

			// First, we need to check if we are building in debug mode.
			let debug = !args.iter().any(|arg| arg.eq("--release"));

			// Did we find the path specifier?
			let mut found_path_specifier = false;

			// Now we try to go around the argument list.
			for arg in args {
				if arg == "--release" {
					continue; // Skip this argument in its entirety since we found it before.
				}

				if arg.starts_with("--path=") {
					// You found a specifier for the current path.
					found_path_specifier = true;

					// Get the index of the equals to character so we know where we are going.
					let split_point = arg.match_indices("=").next().unwrap().0;

					// Split about the point
					let broken = arg.split_at(split_point + 1).1;

					// Build the project using this path and the 
					match build::build_project(broken, debug) {
						// Since this is Fine, just tell the user we built successfully.
						Ok(_) => {
							return Ok(String::from("[✅] Built project successfully."));
						},
	
						// This is just because.
						Err(error) => {
							return Err(CompilerError::from(error));
						}
					}
				}
			}

			if !found_path_specifier { // If we did not find specific paths..
				// Build the project using this path and the 
				match build::build_project(pwd, debug) {
					// Since this is Fine, just tell the user we built successfully.
					Ok(_) => {
						return Ok(String::from("[✅] Built project successfully."));
					},

					// This is just because.
					Err(error) => {
						return Err(CompilerError::from(error));
					}
				}
			}
		},

		consts::verb::CLEAN 	=> {
			// So, we clean.
		},

		consts::verb::CREATE	=> {
			// So, we create.
		},

		consts::verb::HELP		=> {
			// So, we show the help message.
		},

		consts::verb::INSTALL	=> {
			// So, we show the help message.
		},

		consts::verb::REMOVE	=> {
			// So, we show the help message.
		},

		consts::verb::LOGIN		=> {
			// So, we show the help message.
		},

		consts::verb::PUBLISH		=> {
			// So, we publish a package
		},

		consts::verb::VERSION		=> {
			// So, we show the help message.
		},

		_ => {
			eprintln!("\nError: Unknown command verb '{}'. Expected '{}', '{}', '{}', '{}', '{}', '{}', '{}', '{}' or '{}'",
				verb,
				consts::verb::BUILD,
				consts::verb::CLEAN,
				consts::verb::CREATE,
				consts::verb::HELP,
				consts::verb::INSTALL,
				consts::verb::REMOVE,
				consts::verb::PUBLISH,
				consts::verb::VERSION,
				consts::verb::LOGIN,
			);
		}
	}

	Err(CompilerError::new(consts::error::CompilerErrorKind::UnknownError, String::from("We don't know what happened. This is weird.")))
}

fn main() {
	match handle_args() {
		Ok(message) => {
			println!("\n{}\n", message);
		}, // We do nothing if it is an Okay result.

		// If there was an error, print the error message.
		Err(error) => {
			println!("\n{}\n", error.get_message());
		}
	}
}

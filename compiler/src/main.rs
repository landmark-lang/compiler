// Keeping the features up top
#![feature(iter_advance_by)]

// Imports at about here.
use std::env::{self, current_dir};

// Local imports at about here.
pub mod build;
pub mod consts;
pub mod create;
pub mod emit;
pub mod help;
pub mod lexer;
pub mod parser;


fn main() -> std::io::Result<()> {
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

			// Now we try to go around the argument list.
			for arg in args {
				if arg.starts_with("--path=") {
					// Get the index of the equals to character so we know where we are going.
					let split_point = arg.match_indices("=").next().unwrap().0;

					// Split about the point
					let broken = arg.split_at(split_point + 1).1;

					// Build the project using this path and the 
					return build::build_project(broken, debug);
				}
			}

			// Then, just build the project.
			return build::build_project(pwd, debug);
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

		_ => {
			eprintln!("\nError: Unknown command verb '{}'. Expected '{}', '{}', '{}', or '{}'",
				verb,
				consts::verb::BUILD,
				consts::verb::CLEAN,
				consts::verb::CREATE,
				consts::verb::HELP
			);
		}
	}

	Ok(())
}

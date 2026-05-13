use landmark_frontend::{
    build::{build_package, build_target_triple},
    config::{
        BuildConfig, CompilerPaths, PackageManifest, WARNING_LEVEL_DEFAULT, WARNING_LEVEL_NONE,
    },
};
use std::{env, path::PathBuf, process};

fn usage() {
    eprintln!(
        "Usage: lmc <verb> [options]\n\
         \nVerbs:\n\
         \n  build     Build the current Landmark package\
         \n  install   Build and install the current package to the runtime bin/\
         \n  help      Print this help message\
         \n  version   Print the compiler version\
         \n  clean     (stub) Remove build artifacts\
         \n  get       (stub) Install dependencies\
         \n  remove    (stub) Remove a dependency\
         \n  new       (stub) Create a new package\
         \n\nOptions (for build/install):\
         \n  --debug         Build in debug mode\
         \n  --release       Build in release mode (default)\
         \n  --path=<dir>    Use a custom working directory\
         \n  --warn=<0-3>    Set warning level (0=log, 1=default, 2=problems, 3=none)\n"
    );
}

fn print_version() {
    eprintln!(
        "Landmark Compiler (Rust) v{} (compat version {})",
        landmark_frontend::config::VERSION,
        landmark_frontend::config::VERSION_CODE,
    );
    eprintln!("Target: {}", build_target_triple());
}

/// Derive compiler paths from the path of the running executable.
/// Mirrors `configureDirectories` in `main.go`.
fn configure_directories(exe: &str) -> CompilerPaths {
    let exe_path = PathBuf::from(exe);
    // The executable lives at `<root>/bin/lmc`.  The root is two levels up.
    let root = exe_path
        .parent() // bin/
        .and_then(|p| p.parent()) // root/
        .map(|p| p.to_string_lossy().into_owned())
        .unwrap_or_else(|| ".".to_owned());
    CompilerPaths::from_root(root)
}

fn run_build(install: bool) -> i32 {
    let raw_args: Vec<String> = env::args().skip(2).collect();
    let exe = env::args().next().unwrap_or_else(|| "lmc".into());

    let mut working_directory = env::current_dir()
        .map(|p| p.to_string_lossy().into_owned())
        .unwrap_or_else(|_| ".".to_owned());
    let mut debug_mode = false;
    let mut warning_level = WARNING_LEVEL_DEFAULT;
    let paths = configure_directories(&exe);

    for arg in &raw_args {
        if arg == "--debug" {
            debug_mode = true;
        } else if arg == "--release" {
            debug_mode = false;
        } else if let Some(path) = arg.strip_prefix("--path=") {
            working_directory = PathBuf::from(path)
                .canonicalize()
                .map(|p| p.to_string_lossy().into_owned())
                .unwrap_or_else(|_| path.to_owned());
        } else if let Some(level_str) = arg.strip_prefix("--warn=") {
            match level_str.parse::<u8>() {
                Ok(l) if l <= WARNING_LEVEL_NONE => warning_level = l,
                _ => {
                    eprintln!("❌ Invalid --warn value '{}'. Expected 0–3.", level_str);
                    return 2;
                }
            }
        }
    }

    let manifest = match PackageManifest::read_from(&working_directory) {
        Ok(m) => m,
        Err(e) => {
            eprintln!("❌ \x1b[31mError: {}\x1b[0m", e);
            return 1;
        }
    };

    let config = BuildConfig {
        working_directory,
        debug_mode,
        warning_level,
        paths,
    };

    match build_package(&config, &manifest, install) {
        Ok(()) => 0,
        Err(diagnostics) => {
            for d in &diagnostics {
                eprint!("{}", d.render());
            }
            1
        }
    }
}

fn main() {
    let args: Vec<String> = env::args().collect();

    if args.len() < 2 {
        eprintln!("❌ No verb supplied.");
        usage();
        process::exit(2);
    }

    let exit_code = match args[1].as_str() {
        "build" => run_build(false),
        "install" => run_build(true),
        "help" => {
            usage();
            0
        }
        "version" => {
            print_version();
            0
        }
        "clean" | "get" | "remove" | "new" => {
            eprintln!("⚠️  Verb '{}' is not yet implemented.", args[1]);
            0
        }
        unknown => {
            eprintln!("❌ Unknown verb '{}'.", unknown);
            usage();
            2
        }
    };

    process::exit(exit_code);
}

use landmark_frontend::{
    build::{build_package, build_target_triple},
    config::{
        BuildConfig, CompilerPaths, PackageManifest, WARNING_LEVEL_DEFAULT, WARNING_LEVEL_NONE,
    },
};
use std::{env, path::{Path, PathBuf}, process};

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

/// Derive the compiler installation root from the executable path.
///
/// Supports the Go-style installed layout (`<root>/bin/lmc`) and the Cargo
/// development layout (`<root>/target/{debug,release}/lmc`).
fn compiler_root_from_executable(exe: &Path) -> Option<PathBuf> {
    let normalized = exe.to_string_lossy().replace('\\', "/");

    for marker in ["/bin/lmc", "/target/debug/lmc", "/target/release/lmc"] {
        if let Some(idx) = normalized.rfind(marker) {
            return Some(PathBuf::from(&normalized[..idx]));
        }
    }

    exe.parent().and_then(|p| p.parent()).map(Path::to_path_buf)
}

/// Derive compiler paths from the running executable.
fn configure_directories() -> CompilerPaths {
    let exe_path = env::current_exe().unwrap_or_else(|_| {
        env::args()
            .next()
            .map(PathBuf::from)
            .unwrap_or_else(|| PathBuf::from("lmc"))
    });

    let root = compiler_root_from_executable(&exe_path)
        .or_else(|| env::current_dir().ok())
        .unwrap_or_else(|| PathBuf::from("."));

    CompilerPaths::from_root(root.to_string_lossy().into_owned())
}

fn run_build(install: bool) -> i32 {
    let raw_args: Vec<String> = env::args().skip(2).collect();
    let mut working_directory = env::current_dir()
        .map(|p| p.to_string_lossy().into_owned())
        .unwrap_or_else(|_| ".".to_owned());
    let mut debug_mode = false;
    let mut warning_level = WARNING_LEVEL_DEFAULT;
    let paths = configure_directories();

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

#[cfg(test)]
mod tests {
    use super::compiler_root_from_executable;
    use std::path::Path;

    #[test]
    fn derives_root_from_installed_bin_layout() {
        let root = compiler_root_from_executable(Path::new("/opt/landmark/bin/lmc"))
            .expect("should derive installed root");
        assert_eq!(root.to_string_lossy(), "/opt/landmark");
    }

    #[test]
    fn derives_root_from_cargo_target_layout() {
        let root = compiler_root_from_executable(Path::new(
            "/home/user/projects/compiler/target/debug/lmc",
        ))
        .expect("should derive cargo root");
        assert_eq!(root.to_string_lossy(), "/home/user/projects/compiler");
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

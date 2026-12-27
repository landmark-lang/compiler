mod fmt;

use landmark_frontend::{
    build::{build_package, build_target_triple},
    config::{
        BuildConfig, CompilerPaths, PackageManifest, WARNING_LEVEL_DEFAULT, WARNING_LEVEL_NONE,
    },
};
use std::{
    env,
    path::{Path, PathBuf},
    process,
};

fn usage() {
    eprintln!(
        "Usage: lmc <verb> [options]\n\
         \nVerbs:\n\
         \n  build     Build the current Landmark package\
         \n  fmt       [--check] [--path=<dir>] [targets ...] Format Landmark sources\
         \n  install   Build and install the current package to the runtime bin/\
         \n  help      Print this help message\
         \n  version   Print the compiler version\
         \n  clean     Remove build artifacts\
         \n  get       [--dev] [--from=<mirror>] [package-dir ...] Install and lock dependencies\
         \n  remove    <name ...> Remove project dependencies\
         \n  new       Create a new package\
         \n\nOptions (for build/install):\
         \n  -O0 ... -O3     Optimization level\n  --sanitize      Address and undefined behavior checks\n  --debug         Build in debug mode\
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

    // Share the installation root with the editor. Keep LMK_ROOT as a
    // fallback for existing command-line builds and SDK scripts.
    let root = env::var_os("LMK_HOME")
        .map(PathBuf::from)
        .filter(|p| p.is_absolute())
        .or_else(|| env::var_os("LMK_ROOT").map(PathBuf::from))
        .unwrap_or_else(|| {
            if !root.join("std/std.lmk").exists() && root.join("../std/std.lmk").exists() {
                return root.parent().unwrap().to_owned();
            }
            root
        });
    let mut paths = CompilerPaths::from_root(root.to_string_lossy().into_owned());
    if let Ok(lib) = env::var("LMK_LIB") {
        paths.lib = lib;
    }
    paths
}

fn run_build(install: bool) -> i32 {
    let raw_args: Vec<String> = env::args().skip(2).collect();
    let mut working_directory = env::current_dir()
        .map(|p| p.to_string_lossy().into_owned())
        .unwrap_or_else(|_| ".".to_owned());
    let mut debug_mode = false;
    let mut warning_level = WARNING_LEVEL_DEFAULT;
    let paths = configure_directories();
    let mut optimization = None;
    let mut sanitize = false;

    for arg in &raw_args {
        if arg == "--sanitize" {
            sanitize = true;
        } else if let Some(level) = arg.strip_prefix("-O") {
            optimization = level.parse::<u8>().ok().filter(|v| *v <= 3);
            if optimization.is_none() {
                eprintln!("Expected -O0 to -O3");
                return 2;
            }
        } else if arg == "--debug" {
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
        optimization,
        sanitize,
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

fn run_clean() -> i32 {
    let cwd = env::current_dir().unwrap_or_default();
    let build_dir = cwd.join("build");
    let dist_dir = cwd.join("dist");

    let mut removed = 0;
    for dir in [&build_dir, &dist_dir] {
        if dir.exists() {
            match std::fs::remove_dir_all(dir) {
                Ok(()) => {
                    eprintln!("✅ Removed {:?}", dir);
                    removed += 1;
                }
                Err(e) => {
                    eprintln!("❌ Failed to remove {:?}: {}", dir, e);
                    return 1;
                }
            }
        }
    }

    if removed == 0 {
        eprintln!("ℹ️  No build artifacts to clean.");
    }
    0
}

fn dependencies(args: &[String], remove: bool) -> i32 {
    let paths = configure_directories();
    match landmark_frontend::packages::command(args, Path::new(&paths.lib), remove) {
        Ok(()) => 0,
        Err(e) => {
            eprintln!("Dependency error: {e}");
            1
        }
    }
}

fn run_new_package(args: &[String]) -> i32 {
    let name = args.first().map(|s| s.as_str()).unwrap_or("my_project");
    let cwd = env::current_dir().unwrap_or_default();
    let pkg_dir = cwd.join(name);

    if pkg_dir.exists() {
        eprintln!("❌ Directory '{}' already exists.", pkg_dir.display());
        return 1;
    }

    match std::fs::create_dir_all(pkg_dir.join("src")) {
        Ok(()) => {}
        Err(e) => {
            eprintln!("❌ Failed to create package directory: {}", e);
            return 1;
        }
    }

    let manifest = format!(
        r#"{{"name":"{name}","type":"app","version":"0.1.0","private":false,"pretty-name":"{name}"}}"#
    );
    let main_lmk = r#"fn main(env: mut Environment) {
    Console::printLine("Hello, Landmark!");
}
"#;

    if let Err(e) = std::fs::write(pkg_dir.join("config.json"), &manifest) {
        eprintln!("❌ Failed to write manifest: {}", e);
        return 1;
    }
    if let Err(e) = std::fs::write(pkg_dir.join("src").join("main.lmk"), main_lmk) {
        eprintln!("❌ Failed to write main.lmk: {}", e);
        return 1;
    }

    eprintln!("✅ Created new package '{}' at {:?}", name, pkg_dir);
    0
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
        "fmt" => fmt::run(&args[2..]),
        "help" if args.get(2).is_some_and(|arg| arg == "fmt") => {
            fmt::help();
            0
        }
        "install" => run_build(true),
        "help" => {
            usage();
            0
        }
        "version" => {
            print_version();
            0
        }
        "clean" => run_clean(),
        "get" => dependencies(&args[2..], false),
        "remove" => dependencies(&args[2..], true),
        "new" => run_new_package(&args[2..]),
        unknown => {
            eprintln!("❌ Unknown verb '{}'.", unknown);
            usage();
            2
        }
    };

    process::exit(exit_code);
}

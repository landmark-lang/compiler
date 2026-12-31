mod doctor;
mod fmt;

use landmark_frontend::{
    build::{build_package, build_target_triple, test_package},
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
         \n  build     Build the current Landmark package [--freestanding=aarch64-linux]\
         \n  test      [--list] Discover and run package test files (debug by default)\
         \n  fmt       [--check] [--path=<dir>] [targets ...] Format Landmark sources\
         \n  install   Build and install the current package to the runtime bin/\
         \n  doctor    Set up the SDK, check the native toolchain or update SDK sources\
         \n  help      Print this help message\
         \n  version   Print the compiler version\
         \n  clean     Remove build artifacts\
         \n  add       Add Git, registry or local path dependencies (see lmc help add)\
         \n  get       Restore dependencies, import local packages and verify lmk.lock\
         \n  update    Refresh all or named dependencies within their constraints\
         \n  publish   Tag the committed release locally, optionally --push\
         \n  remove    [--freestanding=aarch64-linux] <name ...> Remove project dependencies\
         \n  new       [--app | --lib] [directory] Create a package\
         \n\nOptions (for build/install/test):\
         \n  -O0 ... -O3     Optimization level\n  --sanitize      Address and undefined behavior checks\n  --debug         Build in debug mode\
         \n  --release       Build in release mode (default)\
         \n  --path=<dir>    Use a custom working directory\
         \n  --warn=<0-3>    Set warning level (0=log, 1=default, 2=problems, 3=none)\n"
    );
}

/// Explain discovery separately from the compact verb list.
fn test_help() {
    println!(
        "Usage: lmc test [--path=<dir>] [--list] [--sanitize] [--debug|--release] [-O0 ... -O3]
Run tests/**/*.lmk, src/test.lmk and src/**/*_test.lmk in sorted order.
Each file provides either #test functions or fn main(). The default is debug.
Use --list to print discovered files without compiling or executing them."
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

/// Recognize Cargo's default profiles on both Unix and Windows.
fn cargo_output(dir: &Path) -> bool {
    dir.ends_with("target/debug") || dir.ends_with("target/release")
}

/// Derive the compiler installation root from the executable path.
///
/// Match directory components rather than parts of a longer path. A bare
/// executable outside bin/ uses its own directory, never its grandparent.
fn compiler_root_from_executable(exe: &Path) -> Option<PathBuf> {
    let dir = exe.parent()?;
    if dir.ends_with("bin") {
        return dir.parent().map(Path::to_owned);
    }
    if cargo_output(dir) {
        return dir.parent()?.parent().map(Path::to_owned);
    }
    Some(dir.to_owned())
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
            // Only a Cargo development binary should borrow a sibling SDK.
            // A fresh bin/lmc may be installed right below another SDK.
            if exe_path.parent().is_some_and(cargo_output)
                && !root.join("std/std.lmk").exists()
                && (root.join("../std/std.lmk").exists()
                    || root.join("../runtime/include/lmk/abi.h").is_file())
            {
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

/// Test builds share all compiler and instrumentation options, with a
/// separate output tree and a debug default for source diagnostics.
fn run_build(install: bool, testing: bool) -> i32 {
    let raw_args: Vec<String> = env::args().skip(2).collect();
    let mut working_directory = env::current_dir()
        .map(|p| p.to_string_lossy().into_owned())
        .unwrap_or_else(|_| ".".to_owned());
    let mut debug_mode = testing;
    let mut list = false;
    let mut warning_level = WARNING_LEVEL_DEFAULT;
    let paths = configure_directories();
    let mut optimization = None;
    let mut sanitize = false;
    let mut freestanding = false;

    for arg in &raw_args {
        if arg.starts_with("--freestanding") {
            if testing || install || arg != "--freestanding=aarch64-linux" {
                eprintln!("Expected lmc build --freestanding=aarch64-linux");
                return 2;
            }
            freestanding = true;
        } else if testing && arg == "--list" {
            list = true;
        } else if arg == "--sanitize" {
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
        } else if testing {
            eprintln!("Unknown test option '{arg}'");
            return 2;
        }
    }

    if testing && !raw_args.iter().any(|arg| arg.starts_with("--path=")) {
        if let Some(root) = Path::new(&working_directory)
            .ancestors()
            .find(|p| p.join("config.json").is_file())
        {
            working_directory = root.to_string_lossy().into_owned();
        }
    }
    let manifest = match landmark_frontend::config::Target::detect(freestanding)
        .and_then(|target| PackageManifest::read_for(&working_directory, target))
    {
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
        freestanding,
        warning_level,
        paths,
    };

    if testing {
        return match test_package(&config, &manifest, list) {
            Ok(()) => 0,
            Err(error) => {
                eprintln!("lmc test: {error}");
                1
            }
        };
    }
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

    #[test]
    fn bare_binary_does_not_select_a_parent_installation() {
        let exe = Path::new("/opt/bin/lmc-tools/sdk/lmc");
        assert_eq!(compiler_root_from_executable(exe).as_deref(), exe.parent());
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

fn dependencies(verb: &str, args: &[String]) -> i32 {
    let paths = configure_directories();
    match landmark_frontend::packages::run(verb, args, Path::new(&paths.lib)) {
        Ok(()) => 0,
        Err(e) => {
            eprintln!("Dependency error: {e}");
            1
        }
    }
}

/// Applications remain the default so existing scripts need no prompt.
fn new_help() {
    println!(
        "Usage: lmc new [--app | --lib] [directory]
  --app             Create an application with src/main.lmk (default)
  --lib, --library  Create a library with src/lib.lmk
  --type <kind>     Select app or library explicitly
The directory defaults to my_project. Its final component is the package name."
    );
}

/// Validate options and the package identity before creating the directory.
/// Both package kinds embed the same ignore rules so the installed compiler
/// can scaffold a project without a separate templates directory or Git.
fn run_new_package(args: &[String]) -> i32 {
    let mut directory = None;
    let mut kind = None;
    let mut args = args.iter().map(String::as_str);
    while let Some(arg) = args.next() {
        let value = match arg {
            "-h" | "--help" => {
                new_help();
                return 0;
            }
            "--lib" | "--library" => "library",
            "--app" => "app",
            "--type" => args.next().unwrap_or_default(),
            arg if arg.starts_with("--type=") => &arg[7..],
            arg if !arg.starts_with('-') && directory.is_none() => {
                directory = Some(arg);
                continue;
            }
            _ => {
                eprintln!("Unexpected argument '{arg}'. See lmc help new.");
                return 2;
            }
        };
        let value = match value {
            "app" => "app",
            "library" | "lib" => "library",
            _ => {
                eprintln!("Expected app or library for --type.");
                return 2;
            }
        };
        if kind.replace(value).is_some() {
            eprintln!("Choose one package type with --app or --lib.");
            return 2;
        }
    }
    let kind = kind.unwrap_or("app");
    let path = Path::new(directory.unwrap_or("my_project"));
    let Some(name) = path.file_name().and_then(|n| n.to_str()) else {
        eprintln!("Expected a package directory name.");
        return 2;
    };
    let package = PackageManifest {
        name: name.into(),
        ..Default::default()
    };
    if let Err(message) = package.validate() {
        eprintln!("{message}");
        return 2;
    }
    let (entry, source) = if kind == "library" {
        ("lib.lmk", "/// Return the sum of two integers.\nexport fn add(left: int, right: int): int {\n    return left + right;\n}\n")
    } else {
        (
            "main.lmk",
            "fn main(env: mut Environment) {\n    Console::printLine(\"Hello, Landmark!\");\n}\n",
        )
    };
    let manifest = serde_json::json!({
        "name": name, "type": kind, "version": "0.1.0", "private": false, "prettyName": name
    });
    // Reserve the leaf directory exclusively. Two simultaneous invocations
    // must never overwrite each other's manifest or an existing project.
    let create = || -> std::io::Result<()> {
        if let Some(parent) = path.parent() {
            std::fs::create_dir_all(parent)?;
        }
        std::fs::create_dir(path)?;
        std::fs::create_dir(path.join("src"))?;
        std::fs::write(path.join("config.json"), format!("{manifest:#}\n"))?;
        std::fs::write(
            path.join(".gitignore"),
            include_str!("../templates/gitignore"),
        )?;
        std::fs::write(path.join("src").join(entry), source)
    };
    if let Err(err) = create() {
        eprintln!("Could not create '{}' ({err}).", path.display());
        return 1;
    }
    eprintln!("Created {kind} '{name}' at {}", path.display());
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
        "build" => run_build(false, false),
        "test" if args.iter().skip(2).any(|a| a == "--help" || a == "-h") => {
            test_help();
            0
        }
        "test" => run_build(false, true),
        "help" if args.get(2).is_some_and(|a| a == "test") => {
            test_help();
            0
        }
        "fmt" => fmt::run(&args[2..]),
        "help" if args.get(2).is_some_and(|arg| arg == "fmt") => {
            fmt::help();
            0
        }
        "install" => run_build(true, false),
        "doctor" => doctor::run(&args[2..]),
        "help" if args.get(2).is_some_and(|a| a == "doctor") => {
            doctor::help();
            0
        }
        "help" if args.get(2).is_some_and(|a| a == "new") => {
            new_help();
            0
        }
        "help"
            if args.get(2).is_some_and(|a| {
                matches!(a.as_str(), "get" | "add" | "update" | "remove" | "publish")
            }) =>
        {
            landmark_frontend::packages::help();
            0
        }
        "help" => {
            usage();
            0
        }
        "version" => {
            print_version();
            0
        }
        "clean" => run_clean(),
        verb @ ("get" | "add" | "update" | "remove" | "publish") => dependencies(verb, &args[2..]),
        "new" => run_new_package(&args[2..]),
        unknown => {
            eprintln!("❌ Unknown verb '{}'.", unknown);
            usage();
            2
        }
    };

    process::exit(exit_code);
}

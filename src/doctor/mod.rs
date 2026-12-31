//! First-run SDK setup. Only an explicit doctor invocation may acquire
//! SDK sources or edit a user's environment. Normal builds remain offline.
mod environment;
mod sdk;

use landmark_frontend::{
    build::build_package,
    config::{c_compiler, BuildConfig, CompilerPaths, PackageManifest, Target, SDK_ABI},
};
use std::{env, fs, path::Path, process::Command};

type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>;

/// Describe what is written and which operations require network access.
pub fn help() {
    println!(
        "Usage: lmc doctor [--home <directory>] [--update | --check] [--no-env | --shell <name>]

Install missing standard library and runtime sources from stable, create
bin and lib, and compile and link a temporary hosted program.
After cargo install, the default SDK root is the parent of Cargo's bin directory.
  --home <dir>   Absolute SDK root (default LMK_HOME, LMK_ROOT or executable layout)
  --update       Refresh doctor-managed sources, preserving local work
  --check        Check the current installation offline without changing it
  --no-env       Leave shell profiles and user environment variables unchanged
  --shell <name> Select bash, zsh, sh or fish on Unix (default SHELL)
  -h, --help     Show this help

On Windows setup updates the current user's environment. Open a new terminal
after setup. CC selects the C compiler and LMK_LIB overrides the package cache."
    );
}

#[derive(Default)]
struct Options {
    home: Option<String>,
    shell: Option<String>,
    check: bool,
    update: bool,
    no_env: bool,
}

impl Options {
    /// Reject ambiguous options and relative destinations before making any changes.
    fn parse(args: &[String]) -> Result<Self> {
        let mut options = Self::default();
        let mut args = args.iter().map(String::as_str);
        while let Some(arg) = args.next() {
            let (flag, inline) = arg
                .split_once('=')
                .map_or((arg, None), |(k, v)| (k, Some(v)));
            match flag {
                "--check" if inline.is_none() => options.check = true,
                "--update" if inline.is_none() => options.update = true,
                "--no-env" if inline.is_none() => options.no_env = true,
                "--home" | "--shell" => {
                    let value = inline
                        .or_else(|| args.next())
                        .filter(|v| !v.is_empty() && !v.starts_with('-'))
                        .ok_or_else(|| format!("Expected a value for {flag}"))?;
                    let option = if flag == "--home" {
                        &mut options.home
                    } else {
                        &mut options.shell
                    };
                    if option.replace(value.to_owned()).is_some() {
                        return Err(format!("Specify {flag} only once").into());
                    }
                }
                _ => return Err(format!("Unknown option '{arg}'. See lmc help doctor").into()),
            }
        }
        if options.check && options.update {
            return Err("Choose --check or --update".into());
        }
        if let Some(shell) = options.shell.as_deref() {
            if options.check || options.no_env || cfg!(windows) {
                return Err("--shell requires Unix environment setup".into());
            }
            if !matches!(shell, "bash" | "zsh" | "sh" | "fish") {
                return Err("Expected bash, zsh, sh or fish for --shell".into());
            }
        }
        Ok(options)
    }

    /// Keep install paths identical to build paths. Never interpret an invalid
    /// LMK_HOME as permission to write into the compiler's parent directory.
    fn paths(&self) -> Result<CompilerPaths> {
        let paths = match &self.home {
            Some(home) => {
                let mut paths = CompilerPaths::from_root(home);
                // A shell configured by an earlier doctor run exports both
                // variables. Move its default cache with --home, but preserve
                // an independently configured package directory.
                if let Ok(lib) = env::var("LMK_LIB") {
                    let previous = env::var_os("LMK_HOME").or_else(|| env::var_os("LMK_ROOT"));
                    if !previous.is_some_and(|root| Path::new(&root).join("lib") == Path::new(&lib))
                    {
                        paths.lib = lib;
                    }
                }
                paths
            }
            None => {
                if env::var_os("LMK_HOME").is_some_and(|home| !Path::new(&home).is_absolute()) {
                    return Err("LMK_HOME must be absolute. Use --home to override it".into());
                }
                super::configure_directories()
            }
        };
        for (label, value) in [("LMK_HOME", &paths.root), ("LMK_LIB", &paths.lib)] {
            let dir = Path::new(value);
            if !dir.is_absolute() || dir.parent().is_none() || value.contains(['\r', '\n']) {
                return Err(format!(
                    "{label} must name an absolute directory below the filesystem root"
                )
                .into());
            }
        }
        env::join_paths([Path::new(&paths.root).join("bin")])?;
        if cfg!(windows) && paths.root.contains(';') {
            return Err("LMK_HOME cannot contain the Windows PATH separator".into());
        }
        Ok(paths)
    }
}

/// Invalid command lines return 2. Setup and diagnostic failures return 1.
pub fn run(args: &[String]) -> i32 {
    if args.iter().any(|s| s == "--help" || s == "-h") {
        help();
        return 0;
    }
    let (paths, options) = match Options::parse(args).and_then(|o| Ok((o.paths()?, o))) {
        Ok(settings) => settings,
        Err(error) => {
            eprintln!("lmc doctor: {error}");
            return 2;
        }
    };
    match setup(&options, &paths) {
        Ok(()) => {
            println!("Landmark SDK is ready (ABI {SDK_ABI}).");
            0
        }
        Err(error) => {
            eprintln!("lmc doctor: {error}");
            1
        }
    }
}

/// Show the driver and effective target, including any wrapper selected by CC.
fn toolchain() -> Result<Target> {
    let compiler = c_compiler();
    let name = compiler.to_string_lossy();
    let output = Command::new(&compiler)
        .arg("--version")
        .output()
        .map_err(|e| {
            format!("Cannot run C compiler '{name}' ({e}). Install Clang or GCC or set CC")
        })?;
    if !output.status.success() {
        return Err(format!("'{name} --version' failed. Check CC").into());
    }
    let version = String::from_utf8_lossy(&output.stdout);
    println!(
        "C compiler: {name} ({})",
        version.lines().next().unwrap_or("unknown version")
    );
    let target = Target::detect(false)?;
    println!("C target: {}-{} (GNU C17)", target.arch, target.os);
    Ok(target)
}

/// Exercise the actual frontend, runtime sources, archiver and libuv linker
/// flags in an isolated package. Never run the resulting executable.
fn smoke_test(paths: &CompilerPaths, target: Target) -> Result<()> {
    let tmp = tempfile::tempdir()?;
    let root = tmp.path();
    fs::create_dir(root.join("src"))?;
    fs::write(
        root.join("config.json"),
        r#"{"name":"sdk_check","version":"1.0.0","type":"app"}"#,
    )?;
    fs::write(root.join("src/main.lmk"), "fn main() {}\n")?;
    let mut config = BuildConfig::new(root.to_string_lossy().into_owned(), paths.clone());
    config.optimization = Some(0);
    let manifest = PackageManifest::read_for(&config.working_directory, target)?;
    build_package(&config, &manifest, false).map_err(|diagnostics| {
        let message: String = diagnostics.iter().map(|d| d.render()).collect();
        format!("Hosted build failed. Check CC, ar and libuv (LMK_LIBUV).\n{message}")
    })?;
    println!("Hosted build: compiled and linked with ar and libuv.");
    Ok(())
}

/// Attempt source setup even when the C tools are missing. An editor can use
/// a fresh SDK immediately, while updates require a successful test build.
fn setup(options: &Options, paths: &CompilerPaths) -> Result<()> {
    println!("LMK_HOME: {}\nLMK_LIB: {}", paths.root, paths.lib);
    let target = toolchain();
    if let Err(error) = &target {
        eprintln!("Toolchain: {error}");
    }
    let home = Path::new(&paths.root);
    for dir in [home.join("bin"), paths.lib.clone().into()] {
        if options.check {
            if !dir.is_dir() {
                return Err(format!("Missing directory {}. Run lmc doctor", dir.display()).into());
            }
        } else {
            fs::create_dir_all(&dir)
                .map_err(|e| format!("Cannot create {}: {e}", dir.display()))?;
        }
    }
    let tested = sdk::prepare(paths, options, |candidate| {
        smoke_test(candidate, *target.as_ref().map_err(|e| e.to_string())?)
    })?;
    if !options.no_env && !options.check {
        environment::configure(paths, options.shell.as_deref())?;
    }
    if !tested {
        smoke_test(paths, target?)?;
    }
    Ok(())
}

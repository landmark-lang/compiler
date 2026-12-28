//! Discover independent test executables. Test roots use the package's
//! ordinary dependency graph and native toolchain. They never replace
//! installed binaries, library archives, production C output or checksums.
use super::*;
use std::path::PathBuf;
use std::process::Command;

/// Classify an existing file or an unsaved editor buffer using the same
/// package-relative names. Discovery separately excludes symlinks and hidden trees.
pub fn is_test_source(root: &Path, path: &Path) -> bool {
    let Ok(relative) = path.strip_prefix(root) else {
        return false;
    };
    let Some(name) = relative.file_name().and_then(|s| s.to_str()) else {
        return false;
    };
    name.ends_with(".lmk")
        && (relative.starts_with("tests")
            || (relative.starts_with("src")
                && (name.ends_with("_test.lmk") || relative == Path::new("src/test.lmk"))))
}

/// Select suites by filename. Never follow symlinks, nested packages or
/// hidden directories. A deterministic order keeps failure logs reproducible.
fn discover(root: &Path) -> Result<Vec<PathBuf>, String> {
    let mut files = Vec::new();
    for folder in ["src", "tests"] {
        let top = root.join(folder);
        if !top.try_exists().map_err(|e| e.to_string())? || top.is_symlink() {
            continue;
        }
        let mut pending = vec![top.clone()];
        while let Some(dir) = pending.pop() {
            if dir.join("config.json").is_file() {
                continue;
            }
            for entry in fs::read_dir(&dir).map_err(|e| format!("{}: {e}", dir.display()))? {
                let entry = entry.map_err(|e| e.to_string())?;
                let kind = entry.file_type().map_err(|e| e.to_string())?;
                let path = entry.path();
                let name = entry.file_name();
                let name = name.to_string_lossy();
                if name.starts_with('.') {
                    continue;
                }
                if kind.is_dir() {
                    pending.push(path);
                } else if kind.is_file() && is_test_source(root, &path) {
                    files.push(path);
                }
            }
        }
    }
    files.sort();
    Ok(files)
}

/// Run every suite in a separate process so a trap cannot suppress later
/// suites. Serialize access to the shared test binary and object cache
/// across simultaneous invocations in the same package and profile.
pub fn run(config: &BuildConfig, manifest: &PackageManifest, list: bool) -> Result<(), String> {
    manifest.validate()?;
    let root = Path::new(&config.working_directory);
    let files = discover(root)?;
    if files.is_empty() {
        return Err("No tests found in tests/, src/test.lmk or src/**/*_test.lmk".into());
    }
    if list {
        for path in files {
            println!("{}", path.strip_prefix(root).unwrap().display());
        }
        return Ok(());
    }
    let mut app = manifest.clone();
    app.r#type = "app".into();
    let output = root.join("build/test").join(if config.debug_mode {
        "debug"
    } else {
        "release"
    });
    fs::create_dir_all(&output).map_err(|e| e.to_string())?;
    let lock = fs::OpenOptions::new()
        .create(true)
        .truncate(false)
        .write(true)
        .open(output.join(".runner.lock"))
        .map_err(|e| e.to_string())?;
    lock.lock().map_err(|e| e.to_string())?;
    let mut failed = 0;
    for path in &files {
        let label = path.strip_prefix(root).unwrap().display();
        eprintln!("Testing {label}");
        let plan = BuildPlan {
            main_file: path
                .to_str()
                .ok_or("Test path is not valid UTF-8")?
                .to_owned(),
            output_dir: output.to_string_lossy().into_owned(),
            dist_dir: output.join("generated").to_string_lossy().into_owned(),
            executable: output.join("suite").to_string_lossy().into_owned(),
        };
        if let Err(errors) = compile(config, &app, &plan, true) {
            for diagnostic in errors {
                eprint!("{}", diagnostic.render());
            }
            failed += 1;
            continue;
        }
        match Command::new(&plan.executable).current_dir(root).status() {
            Ok(status) if status.success() => continue,
            Ok(status) => eprintln!("{label} failed with {status}"),
            Err(error) => eprintln!("Cannot run {label}: {error}"),
        }
        failed += 1;
    }
    eprintln!(
        "{} test files passed, {failed} failed",
        files.len() - failed
    );
    if failed > 0 {
        Err("Package tests failed".into())
    } else {
        Ok(())
    }
}

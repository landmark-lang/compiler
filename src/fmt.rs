//! File selection and writes for `lmc fmt`. Layout lives in the shared
//! frontend, so formatting never requires an SDK or a successful build.
use landmark_frontend::formatter::{format_source, INDENT};
use std::{
    collections::BTreeSet,
    env, fs,
    io::{self, Write},
    path::{Path, PathBuf},
};

pub fn help() {
    println!(
        "Usage: lmc fmt [--check] [--path=<dir>] [file or directory ...]

Format .lmk and .landmark files in place using four spaces.
Without targets, format the enclosing package's src and tests trees, the standard
library, or the current source directory. Use . to select this directory only.
  --check       List files that need formatting and exit with status 1 without writing
  --path=<dir>  Resolve targets from this directory
  -h, --help    Show this help"
    );
}

pub fn run(args: &[String]) -> i32 {
    let mut check = false;
    let mut base = None;
    let mut targets = vec![];
    let mut args = args.iter().map(String::as_str);
    while let Some(arg) = args.next() {
        match arg {
            "--help" | "-h" => {
                help();
                return 0;
            }
            "--check" => check = true,
            "--" => {
                targets.extend(args);
                break;
            }
            _ if arg == "--path" || arg.starts_with("--path=") => {
                let dir = arg.strip_prefix("--path=").or_else(|| args.next());
                if base.is_some() || dir.is_none_or(|d| d.is_empty() || d.starts_with('-')) {
                    eprintln!("lmc fmt: expected one directory for --path");
                    return 2;
                }
                base = dir.map(PathBuf::from);
            }
            _ if arg.starts_with('-') => {
                eprintln!("lmc fmt: unknown option '{arg}'");
                return 2;
            }
            _ => targets.push(arg),
        }
    }
    match execute(base.as_deref(), &targets, check) {
        Ok(dirty) => i32::from(check && dirty),
        Err(message) => {
            eprintln!("lmc fmt: {message}");
            1
        }
    }
}

fn source(path: &Path) -> bool {
    matches!(
        path.extension().and_then(|s| s.to_str()),
        Some("lmk" | "landmark")
    )
}

fn failure(path: &Path, e: io::Error) -> String {
    format!("{}: {e}", path.display())
}

/// A package selects src, while a standalone directory (including the
/// standard library) owns its modules directly. Never follow a directory
/// link into another tree or pick up an unrelated nested package.
fn collect(path: &Path, files: &mut BTreeSet<PathBuf>) -> Result<(), String> {
    let kind = fs::symlink_metadata(path)
        .map_err(|e| failure(path, e))?
        .file_type();
    if kind.is_file() && source(path) {
        files.insert(path.canonicalize().map_err(|e| failure(path, e))?);
        return Ok(());
    }
    if !kind.is_dir() {
        return Err(format!(
            "{}: expected a source file or directory, not a link or other file",
            path.display()
        ));
    }
    let root = if path.join("config.json").is_file() {
        path.join("src")
    } else {
        path.to_owned()
    };
    if root.is_symlink() {
        return Err(format!(
            "{}: refusing to traverse a symbolic link",
            root.display()
        ));
    }
    let mut pending = vec![root];
    if path.join("config.json").is_file() {
        let tests = path.join("tests");
        if tests.is_dir() && !tests.is_symlink() && !tests.join("config.json").is_file() {
            pending.push(tests);
        }
    }
    while let Some(dir) = pending.pop() {
        for entry in fs::read_dir(&dir).map_err(|e| failure(&dir, e))? {
            let entry = entry.map_err(|e| failure(&dir, e))?;
            let name = entry.file_name();
            let name = name.to_string_lossy();
            if name.starts_with('.') {
                continue;
            }
            let child = entry.path();
            let kind = entry.file_type().map_err(|e| failure(&child, e))?;
            if kind.is_dir()
                && !matches!(
                    name.as_ref(),
                    "build" | "dist" | "out" | "target" | "vendor" | "node_modules"
                )
                && !child.join("config.json").is_file()
            {
                pending.push(child);
            } else if kind.is_file() && source(&child) {
                files.insert(child.canonicalize().map_err(|e| failure(&child, e))?);
            }
        }
    }
    Ok(())
}

fn execute(base: Option<&Path>, targets: &[&str], check: bool) -> Result<bool, String> {
    let cwd = env::current_dir().map_err(|e| e.to_string())?;
    let mut files = BTreeSet::new();
    if targets.is_empty() {
        // Invoking fmt inside src/helpers should also reach sibling modules.
        let root = base.or_else(|| {
            cwd.ancestors()
                .find(|dir| dir.join("config.json").is_file() || dir.join("std.lmk").is_file())
        });
        // Avoid rewriting unrelated trees when invoked above a checkout.
        if root.is_none()
            && !fs::read_dir(&cwd)
                .map_err(|e| failure(&cwd, e))?
                .flatten()
                .any(|entry| source(&entry.path()))
        {
            return Err(
                "no enclosing Landmark package found. Pass an explicit file or directory".into(),
            );
        }
        collect(root.unwrap_or(&cwd), &mut files)?;
    } else {
        for target in targets {
            collect(&base.unwrap_or(&cwd).join(target), &mut files)?;
        }
    }
    if files.is_empty() {
        return Err("no Landmark source files found".into());
    }

    // Preflight every input before modifying any source. A malformed file
    // late in the traversal must not leave an earlier file reformatted.
    let mut changes = vec![];
    for path in files {
        let original = fs::read_to_string(&path).map_err(|e| failure(&path, e))?;
        let output =
            format_source(&original, INDENT).map_err(|e| format!("{}: {e}", path.display()))?;
        if output != original {
            if !check
                && fs::metadata(&path)
                    .map_err(|e| failure(&path, e))?
                    .permissions()
                    .readonly()
            {
                return Err(format!("{}: source is read-only", path.display()));
            }
            changes.push((path, original, output));
        }
    }
    for (path, original, output) in &changes {
        let label = path.strip_prefix(&cwd).unwrap_or(path).display();
        if check {
            println!("Would format {label}");
        } else {
            replace(path, original, output).map_err(|e| failure(path, e))?;
            println!("Formatted {label}");
        }
    }
    Ok(!changes.is_empty())
}

/// Stage beside the original for a same-filesystem rename. Never truncate a
/// source on a failed write or replace an edit made during batch formatting.
fn replace(path: &Path, original: &str, output: &str) -> io::Result<()> {
    let permissions = fs::metadata(path)?.permissions();
    if permissions.readonly() {
        return Err(io::Error::new(
            io::ErrorKind::PermissionDenied,
            "source is read-only",
        ));
    }
    let temp = path.with_extension(format!("fmt-{}.tmp", std::process::id()));
    let mut file = fs::File::create_new(&temp)?;
    let result = (|| {
        file.write_all(output.as_bytes())?;
        file.set_permissions(permissions)?;
        file.sync_all()?;
        drop(file);
        if path.is_symlink() || fs::read(path)? != original.as_bytes() {
            return Err(io::Error::other("source changed during formatting"));
        }
        fs::rename(&temp, path)
    })();
    if result.is_err() {
        let _ = fs::remove_file(&temp);
    }
    result
}

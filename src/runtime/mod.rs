//! Build the same static runtime as Meson, using the application's toolchain
//! and instrumentation. Keep source, object and archive paths separate.
use crate::config::BuildConfig;
use sha2::{Digest, Sha256};
use std::{
    fs,
    path::{Path, PathBuf},
    process::Command,
};

/// Run a native tool and include its exit status and stderr in build failures.
pub fn run(cmd: &mut Command) -> Result<(), String> {
    let output = cmd.output().map_err(|e| format!("{cmd:?}: {e}"))?;
    if output.status.success() {
        Ok(())
    } else {
        Err(format!(
            "{cmd:?} exited with {}\n{}",
            output.status,
            String::from_utf8_lossy(&output.stderr)
        ))
    }
}

/// Construct the shared compiler command for package and runtime sources.
pub fn cc(config: &BuildConfig) -> Command {
    let mut cmd = Command::new(std::env::var_os("CC").unwrap_or_else(|| "cc".into()));
    cmd.args([
        "-std=gnu17",
        "-pthread",
        "-Werror=implicit-function-declaration",
        "-Werror=incompatible-pointer-types",
    ])
    .arg(format!("-O{}", config.level()))
    .arg(format!("-I{}/runtime/include", config.paths.root));
    if config.debug_mode || config.sanitize {
        cmd.arg("-g");
    }
    if config.sanitize {
        cmd.args([
            "-fsanitize=address,undefined",
            "-fno-sanitize-recover=all",
            "-fno-omit-frame-pointer",
        ]);
    }
    cmd
}
/// Include headers in the archive fingerprint even though only C files produce objects.
fn collect(dir: &Path, files: &mut Vec<PathBuf>) -> std::io::Result<()> {
    for entry in fs::read_dir(dir)? {
        let path = entry?.path();
        if path.is_dir() {
            collect(&path, files)?;
        } else if matches!(path.extension().and_then(|e| e.to_str()), Some("c" | "h")) {
            files.push(path);
        }
    }
    Ok(())
}

/// Build the package object and its matching runtime archive.
///
/// Hash the tool invocation, architecture, source files and headers before
/// reusing the archive. Keep runtime objects separate from library exports.
/// The final application supplies libuv and links a single runtime.
///
/// # Errors
///
/// A failed compile, archive or link aborts the build before source hashes
/// can be committed by the package driver.
pub fn assemble(
    config: &BuildConfig,
    dir: &Path,
    source: &Path,
    output: &Path,
    app: bool,
) -> Result<(), String> {
    let rt = Path::new(&config.paths.root).join("runtime");
    let obj = dir.join("package.o");
    run(cc(config)
        .args(["-Wall", "-Werror=return-type", "-c"])
        .arg(source)
        .arg("-o")
        .arg(&obj))?;
    let mut files = vec![];
    for sub in ["src", "include"] {
        collect(&rt.join(sub), &mut files)
            .map_err(|e| format!("Runtime at {}: {e}", rt.display()))?;
    }
    files.sort();
    let mut hash = Sha256::new();
    hash.update(format!("{:?} {}", cc(config), std::env::consts::ARCH));
    for f in &files {
        hash.update(f.as_os_str().as_encoded_bytes());
        hash.update(fs::read(f).map_err(|e| e.to_string())?);
    }
    let key = hash
        .finalize()
        .iter()
        .map(|b| format!("{b:02x}"))
        .collect::<String>();
    let archive = dir.join("liblmk_rt.a");
    let stamp = dir.join("runtime.sha256");
    if !archive.is_file() || fs::read_to_string(&stamp).unwrap_or_default() != key {
        let mut objects = vec![];
        for (i, file) in files
            .iter()
            .filter(|p| p.extension().unwrap() == "c")
            .enumerate()
        {
            let path = dir.join(format!("rt_{i}.o"));
            run(cc(config).arg("-c").arg(file).arg("-o").arg(&path))?;
            objects.push(path);
        }
        if archive.exists() {
            fs::remove_file(&archive).map_err(|e| e.to_string())?;
        }
        run(Command::new("ar").arg("rcs").arg(&archive).args(objects))?;
        fs::write(stamp, key).map_err(|e| e.to_string())?;
    }
    if !app {
        return run(Command::new("ar").arg("rcs").arg(output).arg(obj));
    }
    let mut link = cc(config);
    link.arg(obj).arg(archive);
    let uv = rt.join("lib/libuv.a");
    if let Some(path) = std::env::var_os("LMK_LIBUV") {
        link.arg(path);
    } else if cfg!(all(target_os = "macos", target_arch = "aarch64")) && uv.exists() {
        link.arg(uv);
    } else {
        link.arg("-luv");
    }
    if cfg!(target_os = "linux") {
        link.args(["-ldl", "-lrt"]);
    }
    run(link.arg("-lm").arg("-o").arg(output))
}

//! Immutable installs. Hash paths as well as bytes so renames change the lock.
//! Both downloaded trees and local releases pass through the same checks.
use super::{manifest, Result};
use crate::config::{PackageManifest, Target};
use sha2::{Digest, Sha256};
use std::{
    fs,
    io::Read,
    path::{Path, PathBuf},
};

fn paths(root: &Path, relative: &Path, files: &mut Vec<PathBuf>) -> Result<()> {
    let path = root.join(relative);
    let kind = fs::symlink_metadata(&path)
        .map_err(|e| format!("{}: {e}", path.display()))?
        .file_type();
    if kind.is_dir() {
        for item in fs::read_dir(&path).map_err(|e| e.to_string())? {
            paths(
                root,
                &relative.join(item.map_err(|e| e.to_string())?.file_name()),
                files,
            )?;
        }
    } else if kind.is_file() {
        files.push(relative.to_owned());
    } else {
        return Err(format!(
            "Expected a regular package file at {}",
            path.display()
        ));
    }
    Ok(())
}

pub(super) fn contents(root: &Path) -> Result<(Vec<PathBuf>, String)> {
    let mut files = vec![];
    paths(root, Path::new("config.json"), &mut files)?;
    paths(root, Path::new("src"), &mut files)?;
    digest_files(root, files)
}

/// Hash an installed SDK component except for its own receipt. Reject links
/// and special files just as the package cache does before replacing a tree.
pub fn snapshot_digest(root: &Path, receipt: &str) -> Result<String> {
    let mut files = vec![];
    for item in fs::read_dir(root).map_err(|e| e.to_string())? {
        let name = item.map_err(|e| e.to_string())?.file_name();
        if name != receipt {
            paths(root, Path::new(&name), &mut files)?;
        }
    }
    digest_files(root, files).map(|(_, digest)| digest)
}

/// Stable, length-delimited hash of relative names and their file contents.
fn digest_files(root: &Path, mut files: Vec<PathBuf>) -> Result<(Vec<PathBuf>, String)> {
    files.sort();
    let mut hash = Sha256::new();
    // Stream large native assets and use portable package-relative names.
    // Prefix each field with its size to retain the original lock framing.
    let mut block = [0u8; 16384];
    for path in &files {
        let key = path
            .to_str()
            .ok_or("Package paths must be UTF-8")?
            .replace(std::path::MAIN_SEPARATOR, "/");
        hash.update((key.len() as u64).to_le_bytes());
        hash.update(key.as_bytes());
        let mut file = fs::File::open(root.join(path)).map_err(|e| e.to_string())?;
        let size = file.metadata().map_err(|e| e.to_string())?.len();
        hash.update(size.to_le_bytes());
        let mut seen = 0u64;
        loop {
            let n = file.read(&mut block).map_err(|e| e.to_string())?;
            if n == 0 {
                break;
            }
            hash.update(&block[..n]);
            seen += n as u64;
        }
        if seen != size {
            return Err("Package changed while hashing".into());
        }
    }
    Ok((
        files,
        hash.finalize().iter().map(|b| format!("{b:02x}")).collect(),
    ))
}

/// Legacy numeric directories and SemVer directories can coexist, including
/// an explicitly numbered zero. Never put unvalidated text into a path.
pub(super) fn slot(code: Option<u64>, version: &str) -> Result<String> {
    match code {
        Some(n) => Ok(n.to_string()),
        None => Ok(format!(
            "v{}",
            semver::Version::parse(version).map_err(|e| e.to_string())?
        )),
    }
}

pub(super) fn install(root: &Path, lib: &Path, target: Target) -> Result<PackageManifest> {
    let m = manifest(root, target)?;
    semver::Version::parse(&m.version).map_err(|e| e.to_string())?;
    let dest = lib.join(&m.name).join(slot(m.version_code, &m.version)?);
    publish(root, &dest, None)?;
    Ok(m)
}

/// Stage on the destination filesystem. An occupied slot must already have
/// identical contents. Recheck before publishing if the source was pinned.
pub(super) fn publish(root: &Path, dest: &Path, expected: Option<&str>) -> Result<()> {
    let (files, hash) = contents(root)?;
    if expected.is_some_and(|h| h != hash) {
        return Err("Downloaded package differs from lmk.lock".into());
    }
    let parent = dest.parent().ok_or("Missing package directory")?;
    fs::create_dir_all(parent).map_err(|e| e.to_string())?;
    let stage = tempfile::Builder::new()
        .prefix(".stage-")
        .tempdir_in(parent)
        .map_err(|e| e.to_string())?;
    fs::create_dir(stage.path().join("src")).map_err(|e| e.to_string())?;
    for file in files {
        let target = stage.path().join(&file);
        fs::create_dir_all(target.parent().unwrap()).map_err(|e| e.to_string())?;
        fs::copy(root.join(file), target).map_err(|e| e.to_string())?;
    }
    if contents(stage.path())?.1 != hash {
        return Err("Package changed during installation".into());
    }
    // Serialize only the final publication, including two concurrent first
    // installs. No fetch or compilation happens while holding this lock.
    let guard = fs::OpenOptions::new()
        .create(true)
        .truncate(false)
        .read(true)
        .write(true)
        .open(parent.join(".install.lock"))
        .map_err(|e| e.to_string())?;
    guard.lock().map_err(|e| e.to_string())?;
    if dest.try_exists().map_err(|e| e.to_string())? {
        if contents(dest)?.1 != hash {
            return Err(format!(
                "Different contents already installed at {}",
                dest.display()
            ));
        }
        return Ok(());
    }
    fs::rename(stage.path(), dest).map_err(|e| e.to_string())
}

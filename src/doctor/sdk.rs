//! SDK snapshots are installed outside the package cache. Receipts bind a
//! component to its upstream revision and to the files that doctor installed.
use super::{CompilerPaths, Options, Result};
use landmark_frontend::packages::{fetch_stable_snapshot, snapshot_digest};
use serde::{Deserialize, Serialize};
use std::{fs, path::Path};

const RECEIPT: &str = ".lmc-sdk.json";

/// Runtime builds only consume the C sources, headers and bundled macOS
/// archive. The standard library is itself the root of a Landmark namespace.
struct Component<'a> {
    name: &'static str,
    repository: &'a str,
    selection: &'static [&'static str],
}

const COMPONENTS: [Component<'static>; 2] = [
    Component {
        name: "std",
        repository: "https://github.com/landmark-lang/stdlib.git",
        selection: &[],
    },
    Component {
        name: "runtime",
        repository: "https://github.com/landmark-lang/runtime.git",
        selection: &["include", "src", "lib/libuv.a", "LICENSE"],
    },
];

#[derive(Serialize, Deserialize)]
struct Receipt {
    component: String,
    revision: String,
    sha256: String,
}

#[derive(PartialEq, Eq, Debug)]
enum State {
    Missing,
    External,
    Installed(String),
}

/// A checkout, symlink or unmarked nonempty directory belongs to the user.
/// Refuse replacements after local edits, including newly added files.
fn inspect(path: &Path, name: &str) -> Result<State> {
    let meta = match fs::symlink_metadata(path) {
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(State::Missing),
        other => other?,
    };
    if !meta.is_dir() || path.join(".git").exists() {
        return Ok(State::External);
    }
    if fs::read_dir(path)?.next().transpose()?.is_none() {
        return Ok(State::Missing);
    }
    let marker = path.join(RECEIPT);
    if !marker.try_exists()? {
        return Ok(State::External);
    }
    if !fs::symlink_metadata(&marker)?.is_file() {
        return Err(format!("Invalid SDK receipt at {}", marker.display()).into());
    }
    let receipt: Receipt = serde_json::from_slice(&fs::read(&marker)?)
        .map_err(|e| format!("Invalid SDK receipt at {}: {e}", marker.display()))?;
    if receipt.component != name || receipt.sha256 != snapshot_digest(path, RECEIPT)? {
        return Err(format!(
            "Local changes in {}. Move the modified tree aside before reinstalling",
            path.display()
        )
        .into());
    }
    Ok(State::Installed(receipt.revision))
}

/// Validate both halves together, even when only one was downloaded.
fn validate(paths: &CompilerPaths) -> Result<()> {
    for file in [
        Path::new(&paths.std).join("std.lmk"),
        Path::new(&paths.std).join("core.lmk"),
        Path::new(&paths.root).join("runtime/include/lmk/values.h"),
        Path::new(&paths.root).join("runtime/src/entry.c"),
    ] {
        if !file.is_file() {
            return Err(format!(
                "Missing {}. Run lmc doctor with a complete SDK or an empty installation directory",
                file.display()
            )
            .into());
        }
    }
    paths.check_abi()?;
    Ok(())
}

/// Serialize installers on the same filesystem. An offline check never
/// creates a receipt, staging directory or lock file in the installation.
pub(super) fn prepare(
    paths: &CompilerPaths,
    options: &Options,
    test: impl FnOnce(&CompilerPaths) -> Result<()>,
) -> Result<bool> {
    if options.check {
        for component in &COMPONENTS {
            let path = Path::new(&paths.root).join(component.name);
            if let State::Installed(revision) = inspect(&path, component.name)? {
                println!("{}: {revision}", component.name);
            }
        }
        validate(paths)?;
        return Ok(false);
    }
    let lock = fs::OpenOptions::new()
        .create(true)
        .truncate(false)
        .write(true)
        .open(Path::new(&paths.util).join(".lmc-doctor.lock"))?;
    lock.lock()?;
    install(paths, options.update, &COMPONENTS, test)
}

/// Stage complete snapshots next to their final locations. A failed fetch,
/// ABI mismatch or unsuccessful upgrade build leaves the previous SDK intact.
fn install(
    paths: &CompilerPaths,
    update: bool,
    components: &[Component],
    test: impl FnOnce(&CompilerPaths) -> Result<()>,
) -> Result<bool> {
    let home = Path::new(&paths.root);
    let stage = tempfile::Builder::new()
        .prefix(".lmc-sdk-")
        .tempdir_in(home)?;
    let mut candidate = paths.clone();
    let mut changes = Vec::new();
    let mut replacing = false;
    for component in components {
        let name = component.name;
        let path = home.join(name);
        let previous = inspect(&path, name)?;
        match &previous {
            State::External => {
                println!(
                    "{name}: preserving externally managed directory {}",
                    path.display()
                );
                continue;
            }
            State::Installed(revision) if !update => {
                println!("{name}: {revision}");
                continue;
            }
            _ => {}
        }
        let current = match &previous {
            State::Installed(revision) => Some(revision.as_str()),
            _ => None,
        };
        println!("Checking {name} on stable...");
        let tree = stage.path().join(name);
        fs::create_dir(&tree)?;
        let Some(revision) =
            fetch_stable_snapshot(component.repository, &tree, component.selection, current)
                .map_err(|e| format!("Cannot fetch {name}: {e}"))?
        else {
            println!("{name}: already up to date");
            continue;
        };
        replacing |= current.is_some();
        let receipt = Receipt {
            component: name.into(),
            revision,
            sha256: snapshot_digest(&tree, RECEIPT)?,
        };
        serde_json::to_writer_pretty(fs::File::create_new(tree.join(RECEIPT))?, &receipt)?;
        if name == "std" {
            candidate.std = tree.to_string_lossy().into_owned();
        } else {
            candidate.root = stage.path().to_string_lossy().into_owned();
        }
        changes.push((name, previous, receipt.revision));
    }
    validate(&candidate)?;
    if replacing {
        test(&candidate)?;
    }
    if !changes.is_empty() {
        for (name, state, _) in &changes {
            if inspect(&home.join(name), name)? != *state {
                return Err(format!("{name} changed while doctor was running").into());
            }
        }
        publish(home, stage, &changes)?;
        for (name, _, revision) in changes {
            println!("Installed {name} at {revision}");
        }
    }
    Ok(replacing)
}

/// Swap whole directories, undoing completed renames in reverse order on
/// failure. Keep the backup directory if the filesystem prevents recovery.
fn publish(home: &Path, stage: tempfile::TempDir, changes: &[(&str, State, String)]) -> Result<()> {
    let mut undo = Vec::new();
    let result = (|| -> std::io::Result<()> {
        for (name, _, _) in changes {
            let dest = home.join(name);
            let tree = stage.path().join(name);
            if dest.try_exists()? {
                let backup = stage.path().join(format!("old-{name}"));
                fs::rename(&dest, &backup)?;
                undo.push((backup, dest.clone()));
            }
            fs::rename(&tree, &dest)?;
            undo.push((dest, tree));
        }
        Ok(())
    })();
    if let Err(error) = result {
        for (from, to) in undo.into_iter().rev() {
            if let Err(restore) = fs::rename(from, to) {
                let saved = stage.keep();
                return Err(format!(
                    "Install failed ({error}), rollback failed ({restore}). Recovery files: {}",
                    saved.display()
                )
                .into());
            }
        }
        return Err(error.into());
    }
    Ok(())
}

#[cfg(test)]
mod tests;

//! Local dependency installation and reproducible resolution.
//!
//! A cache slot is immutable once published. Removing a dependency edits
//! only the current project, since other projects may share the same slot.
//! Lock entries cover the manifest and every source, including transitive
//! imports. Sort paths before hashing so directory enumeration is irrelevant.
use crate::config::{PackageManifest, Target};
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
use std::{
    collections::BTreeMap,
    fs,
    io::Write,
    path::{Path, PathBuf},
};

type Result<T> = std::result::Result<T, String>;
type Lock = BTreeMap<String, (String, String)>;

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

fn contents(root: &Path) -> Result<(Vec<PathBuf>, String)> {
    let mut files = vec![];
    paths(root, Path::new("config.json"), &mut files)?;
    paths(root, Path::new("src"), &mut files)?;
    files.sort();
    let mut hash = Sha256::new();
    for path in &files {
        let data = fs::read(root.join(path)).map_err(|e| e.to_string())?;
        let key = path
            .to_str()
            .ok_or("Package paths must be UTF-8")?
            .as_bytes();
        for bytes in [key, data.as_slice()] {
            hash.update((bytes.len() as u64).to_le_bytes());
            hash.update(bytes);
        }
    }
    Ok((
        files,
        hash.finalize().iter().map(|b| format!("{b:02x}")).collect(),
    ))
}

/// Stage the complete tree alongside the destination, then publish with
/// one rename. A failed copy cannot be mistaken for an installed library.
fn install(root: &Path, lib: &Path, target: Target) -> Result<PackageManifest> {
    let m = PackageManifest::read_for(&root.to_string_lossy(), target)?;
    m.validate()?;
    semver::Version::parse(&m.version).map_err(|e| e.to_string())?;
    let (files, hash) = contents(root)?;
    let parent = lib.join(&m.name);
    let dest = parent.join(m.version_code.to_string());
    if dest.exists() {
        if contents(&dest)?.1 != hash {
            return Err(format!(
                "Different contents already installed at {}",
                dest.display()
            ));
        }
        return Ok(m);
    }
    fs::create_dir_all(&parent).map_err(|e| e.to_string())?;
    let stage = parent.join(format!(".stage-{}", std::process::id()));
    fs::create_dir(&stage).map_err(|e| e.to_string())?;
    let result = (|| -> Result<()> {
        // A manifest can contain only conditional dependencies. Recreate
        // the empty source root too so its staged digest can be verified.
        fs::create_dir(stage.join("src")).map_err(|e| e.to_string())?;
        for file in files {
            let target = stage.join(&file);
            fs::create_dir_all(target.parent().unwrap()).map_err(|e| e.to_string())?;
            fs::copy(root.join(file), target).map_err(|e| e.to_string())?;
        }
        if contents(&stage)?.1 != hash {
            return Err("Package changed during installation".into());
        }
        fs::rename(&stage, &dest).map_err(|e| e.to_string())
    })();
    if result.is_err() {
        let _ = fs::remove_dir_all(stage);
    }
    result?;
    Ok(m)
}

/// Every edge must satisfy its own constraints, including a second edge
/// to a package whose sources have already been traversed.
fn resolve(m: &PackageManifest, lib: &Path, mirror: Option<&Path>) -> Result<Lock> {
    m.validate()?;
    let mut locked = Lock::new();
    let mut queue = vec![m.clone()];
    while let Some(parent) = queue.pop() {
        for dep in parent.dependencies.iter().chain(&parent.dev_dependencies) {
            let slot = Path::new(&dep.name).join(dep.version_code.to_string());
            if let Some(base) = mirror.filter(|_| !lib.join(&slot).exists()) {
                install(&base.join(&slot), lib, parent.target)?;
            }
            let item = parent.resolve(&lib.to_string_lossy(), &dep.name)?;
            if let Some((id, _)) = locked.get(&dep.name) {
                if *id != item.identity {
                    return Err(format!("Conflicting dependency versions for {}", dep.name));
                }
                continue;
            }
            let (_, hash) = contents(Path::new(&item.root))?;
            locked.insert(dep.name.clone(), (item.identity, hash));
            queue.push(item.manifest);
        }
    }
    Ok(locked)
}

/// Older projects without locks can still build against their SDK. Once
/// present, a lock is verified before any imported source is evaluated.
pub fn verify(root: &Path, lib: &Path, manifest: &PackageManifest) -> Result<()> {
    let file = root.join("lmk.lock");
    if !file.try_exists().map_err(|e| e.to_string())? {
        return Ok(());
    }
    let lock: Lock = serde_json::from_slice(&fs::read(file).map_err(|e| e.to_string())?)
        .map_err(|e| format!("Invalid lmk.lock: {e}"))?;
    if lock != resolve(manifest, lib, None)? {
        return Err(
            "Dependency contents differ from lmk.lock. Review changes before running lmc get"
                .into(),
        );
    }
    Ok(())
}

fn write_json(path: &Path, value: &Value) -> Result<()> {
    let temp = path.with_extension(format!("tmp-{}", std::process::id()));
    let mut file = fs::File::create_new(&temp).map_err(|e| e.to_string())?;
    let result = (|| -> std::io::Result<()> {
        serde_json::to_writer_pretty(&mut file, value)?;
        writeln!(file)?;
        file.sync_all()?;
        fs::rename(&temp, path)
    })();
    if result.is_err() {
        let _ = fs::remove_file(temp);
    }
    result.map_err(|e| e.to_string())
}

/// Update only the selected lists in the original JSON. A different target
/// may legitimately declare another version of the same dependency.
fn remove_from(section: &mut Value, name: &str) -> bool {
    let mut found = false;
    for key in ["dependencies", "dev", "devDependencies"] {
        if let Some(deps) = section.get_mut(key).and_then(Value::as_array_mut) {
            let count = deps.len();
            deps.retain(|dep| dep["name"] != name);
            found |= count != deps.len();
        }
    }
    found
}

/// Preserve unknown manifest fields and the legacy dev key. Resolve the
/// prospective graph before writing anything into the project directory.
pub fn command(args: &[String], lib: &Path, remove: bool) -> Result<()> {
    let mut project = PathBuf::from(".");
    let mut mirror = None;
    let mut dev = false;
    let mut freestanding = false;
    let mut names = vec![];
    for arg in args {
        if let Some(s) = arg.strip_prefix("--path=") {
            project = s.into();
        } else if let Some(s) = arg.strip_prefix("--from=").filter(|_| !remove) {
            mirror = Some(Path::new(s));
        } else if arg == "--freestanding=aarch64-linux" {
            freestanding = true;
        } else if arg == "--dev" && !remove {
            dev = true;
        } else if arg.starts_with('-') {
            return Err(format!("Unknown option {arg}"));
        } else {
            names.push(arg);
        }
    }
    if remove && names.is_empty() {
        return Err("Expected a dependency name".into());
    }
    let config = project.join("config.json");
    let mut raw: Value = serde_json::from_slice(&fs::read(&config).map_err(|e| e.to_string())?)
        .map_err(|e| e.to_string())?;
    let original = raw.clone();
    // Package-only commands work without CC on an ordinary host. Honor a
    // configured wrapper because it may target a different ABI.
    let target = if freestanding || std::env::var_os("CC").is_some() {
        Target::detect(freestanding)?
    } else {
        Target::default()
    };
    let full = serde_json::from_value::<PackageManifest>(raw.clone()).map_err(|e| e.to_string())?;
    let active: Vec<_> = full
        .targets
        .iter()
        .enumerate()
        .filter_map(|(i, rule)| rule.matches(target).then_some(i))
        .collect();
    let selected = full.for_target(target)?;
    selected.validate()?;
    for name in names {
        if remove {
            let mut found = remove_from(&mut raw, name);
            for &i in &active {
                found |= remove_from(&mut raw["targets"][i], name);
            }
            if !found {
                return Err(format!("Unknown dependency {name}"));
            }
        } else {
            let m = install(Path::new(name), lib, target)?;
            // An explicit local install can satisfy an existing conditional
            // declaration without also adding an unconditional dependency.
            if let Some(dep) = selected
                .get_dependency(&m.name)
                .or_else(|| selected.get_dev_dependency(&m.name))
            {
                if dep.version_code != m.version_code {
                    return Err(format!("{} already has a different version code", m.name));
                }
                continue;
            }
            let key = if !dev {
                "dependencies"
            } else if raw.get("dev").is_some() {
                "dev"
            } else {
                "devDependencies"
            };
            let list = raw
                .as_object_mut()
                .ok_or("Expected a manifest")?
                .entry(key)
                .or_insert_with(|| json!([]))
                .as_array_mut()
                .ok_or("Expected a dependency list")?;
            if !list.iter().any(|d| d["name"] == m.name) {
                list.push(json!({"name":m.name,"version":m.version,"versionCode":m.version_code}));
            } else if !list
                .iter()
                .any(|d| d["name"] == m.name && d["versionCode"] == m.version_code)
            {
                return Err(format!("{} already has a different version code", m.name));
            }
        }
    }
    let manifest = serde_json::from_value::<PackageManifest>(raw.clone())
        .map_err(|e| e.to_string())?
        .for_target(target)?;
    let lock = resolve(&manifest, lib, mirror)?;
    if raw != original {
        write_json(&config, &raw)?;
    }
    if let Err(error) = write_json(&project.join("lmk.lock"), &json!(lock)) {
        if raw != original {
            write_json(&config, &original)?;
        }
        return Err(error);
    }
    eprintln!("Verified {} dependencies", lock.len());
    Ok(())
}

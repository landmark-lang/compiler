//! Manifest edits are delayed until the prospective graph resolves.
use super::*;
use serde_json::{json, Value};
use std::io::Write;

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

/// The short host/owner/project form uses HTTPS. An optional @ suffix is a
/// release requirement, or a full commit. Use --branch for moving branches.
pub fn help() {
    println!(
        "Usage: lmc add [--dev] <repository[@version] | directory | package> ...
       lmc add [name] --git=<repository> [--version=REQ | --tag=TAG | --branch=NAME | --rev=COMMIT]
       lmc get [--locked] [--offline] [--from=MIRROR] [directory ...]
       lmc update [name ...]
       lmc remove <name ...>
       lmc publish [--push]

Use --path=PROJECT to select a project, --freestanding=aarch64-linux to select its target.
Git accepts HTTPS, SSH, host/owner/project and local file URLs. A bare name
uses LMK_REGISTRY/NAME.git when configured. Otherwise it selects an installed release.
Use --registry=PREFIX to override the Git server prefix for this invocation.
add records a development directory as a path. get DIR installs a snapshot.
get preserves Git pins. update explicitly refreshes selected dependencies.
publish tags a local release. --push also sends that tag to the manifest's repo."
    );
}

#[derive(Default)]
struct Arguments {
    options: Options,
    project: PathBuf,
    source: Dependency,
    inputs: Vec<String>,
    dev: bool,
    push: bool,
    freestanding: bool,
}

impl Arguments {
    fn parse(verb: &str, args: &[String]) -> Result<Self> {
        let mut a = Self {
            project: ".".into(),
            options: Options {
                registry: std::env::var("LMK_REGISTRY").ok(),
                ..Default::default()
            },
            ..Default::default()
        };
        a.options.update = verb == "update";
        let mut args = args.iter();
        while let Some(arg) = args.next() {
            let (key, value) = arg
                .split_once('=')
                .map_or((arg.as_str(), None), |(k, v)| (k, Some(v)));
            let mut take = || {
                value
                    .or_else(|| args.next().map(String::as_str))
                    .filter(|v| !v.is_empty() && !v.starts_with('-'))
                    .map(str::to_owned)
                    .ok_or_else(|| format!("Missing value for {key}"))
            };
            let adding = matches!(verb, "add" | "get");
            match key {
                "--path" => a.project = take()?.into(),
                "--from" if verb != "remove" && verb != "publish" => {
                    a.options.mirror = Some(take()?.into())
                }
                "--freestanding" if value == Some("aarch64-linux") => a.freestanding = true,
                "--offline" if value.is_none() && verb != "publish" => a.options.offline = true,
                "--locked" if verb == "get" && value.is_none() => a.options.locked = true,
                "--dev" if adding && value.is_none() => a.dev = true,
                "--push" if verb == "publish" && value.is_none() => a.push = true,
                "--git" if adding => a.source.git = take()?,
                "--registry" if adding || verb == "update" => a.options.registry = Some(take()?),
                "--branch" if adding => a.source.branch = take()?,
                "--tag" if adding => a.source.tag = take()?,
                "--rev" | "--revision" if adding => a.source.rev = take()?,
                "--version" if adding => a.source.version = take()?,
                _ if arg.starts_with('-') => {
                    return Err("Unknown dependency option. See lmc help add".into())
                }
                _ => a.inputs.push(arg.clone()),
            }
        }
        let explicit = !a.source.git.is_empty();
        let selector = [
            &a.source.tag,
            &a.source.rev,
            &a.source.branch,
            &a.source.version,
        ]
        .iter()
        .any(|s| !s.is_empty());
        if ((verb == "add" || verb == "remove") && a.inputs.is_empty() && !explicit)
            || (explicit && a.inputs.len() > 1)
            || (selector && !explicit && a.inputs.len() != 1)
            || (verb == "publish" && !a.inputs.is_empty())
            || (a.options.locked && (explicit || !a.inputs.is_empty()))
        {
            return Err("Invalid package arguments. See lmc help add".into());
        }
        if explicit && a.inputs.is_empty() {
            a.inputs.push(String::new())
        }
        if verb == "remove" {
            a.options.offline = true
        }
        Ok(a)
    }
}

/// Split only a trailing selector. The user in an SSH address can also
/// contain an @, before the repository path.
fn split_selector<'a>(input: &'a str, dep: &mut Dependency) -> Result<&'a str> {
    let Some((base, suffix)) = input
        .rsplit_once('@')
        .filter(|(_, s)| !s.contains(['/', ':']))
    else {
        return Ok(input);
    };
    if suffix.is_empty()
        || [&dep.version, &dep.rev, &dep.branch, &dep.tag]
            .iter()
            .any(|s| !s.is_empty())
    {
        return Err("Specify one package selector".into());
    }
    if matches!(suffix.len(), 40 | 64) && suffix.bytes().all(|b| b.is_ascii_hexdigit()) {
        dep.rev = suffix.to_lowercase();
    } else if suffix != "latest" {
        dep.version = suffix
            .strip_prefix('v')
            .filter(|v| Version::parse(v).is_ok())
            .unwrap_or(suffix)
            .into();
    }
    Ok(base)
}

fn check_name(name: &str) -> Result<()> {
    if name.is_empty()
        || !name
            .bytes()
            .all(|c| c.is_ascii_alphanumeric() || matches!(c, b'-' | b'_'))
        || name.eq_ignore_ascii_case("std")
    {
        return Err("Invalid dependency name".into());
    }
    Ok(())
}

/// Cargo-style explicit local paths remain live. The traditional get DIR
/// form publishes a copy under its version code or semantic version slot.
fn addition(
    verb: &str,
    args: &mut Arguments,
    parent: &PackageManifest,
    lib: &Path,
    input: &str,
) -> Result<Dependency> {
    let mut d = args.source.clone();
    let mut local = PathBuf::from(input);
    if !local.is_dir() && !input.contains(':') && args.project.join(input).is_dir() {
        local = args.project.join(input);
    }
    if !d.git.is_empty() {
        if !input.is_empty() {
            check_name(input)?;
            d.name = input.to_owned();
        }
        if Path::new(&d.git).is_dir() {
            let directory = Path::new(&d.git)
                .canonicalize()
                .map_err(|e| e.to_string())?;
            d.git = url::Url::from_file_path(directory)
                .map_err(|_| "Invalid repository path")?
                .to_string();
        }
    } else if local.is_dir() && !input.contains("://") {
        let path = local.as_path();
        let m = if verb == "get" {
            cache::install(path, lib, parent.target)?
        } else {
            let root = path.canonicalize().map_err(|e| e.to_string())?;
            d.path = relative(&parent.resolution.project, &root);
            manifest(&root, parent.target)?
        };
        d.name = m.name.clone();
        if verb == "get" {
            d.version_code = m.version_code;
            if d.version.is_empty() {
                d.version = m.version.clone();
            }
        }
        m.check_dependency(&d)?;
        validate_source(parent, &d)?;
        return Ok(d);
    } else {
        let base = split_selector(input, &mut d)?;
        if base.contains('/') || base.contains(':') {
            d.git = base.to_owned();
        } else {
            check_name(base)?;
            d.name = base.to_owned();
            if let Some(registry) = &args.options.registry {
                d.git = git::named(registry, base)?;
            }
        }
    }
    if !d.git.is_empty() {
        d.git = git::address(&d.git)?
    }
    validate_source(parent, &d)?;
    if !d.git.is_empty() {
        // Re-adding the same request must not advance a branch or require a
        // connection when the consumer already has an applicable pin.
        for old in parent.dependencies.iter().chain(&parent.dev_dependencies) {
            if (d.name.is_empty() || d.name == old.name) && old.git == d.git {
                let mut named = d.clone();
                named.name = old.name.clone();
                if request(&named) == request(old) {
                    return Ok(named);
                }
            }
        }
        let (root, rev) = git::acquire(lib, &d, parent.target, None, args.options.offline)?;
        let m = manifest(&root, parent.target)?;
        d.name = m.name;
        let item = selected(parent, &d, root, Some((&git::fingerprint(&d)?, &rev)))?;
        args.options
            .additions
            .insert(d.name.clone(), pin_for(&item, Some(rev))?);
    }
    Ok(d)
}

/// Add only meaningful properties, preserving unknown fields in the user's
/// original manifest. Never silently change an existing dependency's origin.
fn append(raw: &mut Value, d: &Dependency, dev: bool) -> Result<()> {
    let key = if !dev {
        "dependencies"
    } else if raw.get("dev").is_some() {
        "dev"
    } else {
        "devDependencies"
    };
    let list = raw
        .as_object_mut()
        .ok_or("Expected a package manifest")?
        .entry(key)
        .or_insert_with(|| json!([]))
        .as_array_mut()
        .ok_or("Expected a dependency list")?;
    let mut value = json!(d);
    value.as_object_mut().unwrap().retain(|_, v| v != "");
    list.push(value);
    Ok(())
}

/// The original public entry point remains available to SDK consumers.
pub fn command(args: &[String], lib: &Path, remove: bool) -> Result<()> {
    run(if remove { "remove" } else { "get" }, args, lib)
}

/// Resolve the entire prospective graph before editing the project. Cache
/// entries are shared immutable snapshots and survive removal or rollback.
pub fn run(verb: &str, argv: &[String], lib: &Path) -> Result<()> {
    if argv.iter().any(|a| matches!(a.as_str(), "--help" | "-h")) {
        help();
        return Ok(());
    }
    let mut args = Arguments::parse(verb, argv)?;
    let config = args.project.join("config.json");
    let original_bytes = fs::read(&config).map_err(|e| format!("Cannot read config.json: {e}"))?;
    let mut raw: Value = serde_json::from_slice(&original_bytes).map_err(|e| e.to_string())?;
    let original = raw.clone();
    let target = if args.freestanding || std::env::var_os("CC").is_some() {
        Target::detect(args.freestanding)?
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
    let mut parent = full.for_target(target)?;
    parent.validate()?;
    parent.resolution = Resolution::load(&args.project)?;
    if verb == "publish" {
        return git::publish(&args.project, &parent, args.push);
    }
    if args.options.locked && parent.resolution.lock.is_none() {
        return Err("Missing lmk.lock".into());
    }
    for input in std::mem::take(&mut args.inputs) {
        match verb {
            "remove" => {
                check_name(&input)?;
                let mut found = remove_from(&mut raw, &input);
                for &i in &active {
                    found |= remove_from(&mut raw["targets"][i], &input);
                }
                if !found {
                    return Err(format!("Unknown dependency {input}"));
                }
            }
            "update" => {
                check_name(&input)?;
                if !parent
                    .dependencies
                    .iter()
                    .chain(&parent.dev_dependencies)
                    .any(|d| d.name == input)
                    && !parent
                        .resolution
                        .lock
                        .iter()
                        .flat_map(|l| l.keys())
                        .any(|k| k.rsplit('>').next() == Some(input.as_str()))
                {
                    return Err(format!("Unknown dependency {input}"));
                }
                args.options.names.insert(input);
            }
            "get" | "add" => {
                let dep = addition(verb, &mut args, &parent, lib, &input)?;
                if let Some(old) = parent
                    .get_dependency(&dep.name)
                    .or_else(|| parent.get_dev_dependency(&dep.name))
                {
                    if old.git != dep.git
                        || old.path != dep.path
                        || old.version_code.is_some() && dep.version_code != old.version_code
                        || !old.git.is_empty() && request(old) != request(&dep)
                    {
                        return Err(format!("{} already has a different declaration", dep.name));
                    }
                    args.options.additions.remove(&dep.name);
                    continue;
                }
                append(&mut raw, &dep, args.dev)?;
            }
            _ => return Err("Unsupported package operation".into()),
        }
    }
    let mut next = serde_json::from_value::<PackageManifest>(raw.clone())
        .map_err(|e| e.to_string())?
        .for_target(target)?;
    next.resolution = parent.resolution;
    let (lock, _) = graph(&next, lib, Some(&args.options))?;
    if args.options.locked {
        if next.resolution.lock.as_deref() != Some(&lock) {
            return Err("Dependency contents differ from lmk.lock".into());
        }
    } else {
        if fs::read(&config).map_err(|e| e.to_string())? != original_bytes
            || Resolution::load(&args.project)?.lock != next.resolution.lock
        {
            return Err("Package files changed during resolution. Retry the command".into());
        }
        if raw != original {
            write_json(&config, &raw)?;
        }
        if let Err(error) = write_json(&args.project.join("lmk.lock"), &json!(lock)) {
            if raw != original {
                write_json(&config, &original)?;
            }
            return Err(error);
        }
    }
    // Show the chosen release without printing addresses, credentials or
    // local paths. A dependency may be shared by several importing packages.
    for (key, entry) in &lock {
        let Entry::Pinned(pin) = entry else { continue };
        if next.resolution.lock.as_ref().and_then(|l| l.get(key)) == Some(entry) {
            continue;
        }
        let name = key.rsplit('>').next().unwrap();
        let version = if pin.version.is_empty() {
            String::new()
        } else {
            format!(" {}", pin.version)
        };
        let commit = pin
            .revision
            .as_deref()
            .and_then(|s| s.get(..12))
            .map_or_else(String::new, |rev| format!(" ({rev})"));
        eprintln!("Resolved {name}{version}{commit}");
    }
    let noun = if lock.len() == 1 {
        "dependency"
    } else {
        "dependencies"
    };
    eprintln!("Verified {} {noun}", lock.len());
    Ok(())
}

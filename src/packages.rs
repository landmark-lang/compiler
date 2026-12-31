//! Dependency resolution has two modes. Only explicit package commands can
//! acquire sources. A build or editor query follows the project's lock and
//! uses the same manifest checks without spawning Git or changing the cache.
mod cache;
mod cli;
mod git;
pub use cache::snapshot_digest;
pub use cli::{command, help, run};
pub use git::fetch_stable_snapshot;

use crate::config::{PackageDependency as Dependency, PackageManifest, ResolvedDependency, Target};
use semver::{Version, VersionReq};
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use std::{
    collections::{BTreeMap, HashSet},
    fs,
    path::{Path, PathBuf},
    sync::Arc,
};

type Result<T> = std::result::Result<T, String>;
type Lock = BTreeMap<String, Entry>;

/// Old locks used one [identity, digest] pair per package name. Preserve
/// their exact meaning for verification and permit migration on the next get.
#[derive(Debug, Clone, Serialize, Deserialize, Eq, PartialEq)]
#[serde(untagged)]
enum Entry {
    Legacy((String, String)),
    Pinned(Pin),
}

/// A request fingerprint binds the source and selector as well as the
/// version range. It keeps repository addresses out of distributed locks.
#[derive(Debug, Clone, Serialize, Deserialize, Eq, PartialEq)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
struct Pin {
    identity: String,
    version: String,
    #[serde(skip_serializing_if = "Option::is_none")]
    version_code: Option<u64>,
    request: String,
    sha256: String,
    #[serde(skip_serializing_if = "Option::is_none")]
    revision: Option<String>,
    /// Source fingerprint used to recover a named package offline without
    /// recording the configured server prefix in the lock.
    #[serde(skip_serializing_if = "Option::is_none")]
    repository: Option<String>,
}

fn digest(bytes: &[u8]) -> String {
    Sha256::digest(bytes)
        .iter()
        .map(|b| format!("{b:02x}"))
        .collect()
}

fn request(d: &Dependency) -> String {
    digest(&serde_json::to_vec(d).expect("dependency is serializable"))
}

/// One shared graph per compilation. The importing package determines the
/// edge, so two libraries can depend on separate releases of the same name.
#[derive(Debug, Default, Clone)]
pub struct Resolution {
    directory: PathBuf,
    project: PathBuf,
    owner: Option<String>,
    lock: Option<Arc<Lock>>,
    repository: Option<String>,
    remote: bool,
}

impl Resolution {
    pub(crate) fn load(root: &Path) -> Result<Self> {
        let lock = match fs::read(root.join("lmk.lock")) {
            Ok(bytes) => Some(Arc::new(
                serde_json::from_slice(&bytes).map_err(|e| format!("Invalid lmk.lock: {e}"))?,
            )),
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => None,
            Err(e) => return Err(format!("Cannot read lmk.lock: {e}")),
        };
        Ok(Self {
            directory: root.to_owned(),
            project: root.canonicalize().unwrap_or_else(|_| root.to_owned()),
            lock,
            ..Default::default()
        })
    }

    pub(crate) fn namespace<'a>(&'a self, fallback: &'a str) -> &'a str {
        self.owner.as_deref().unwrap_or(fallback)
    }

    pub(crate) fn versioned_edges(&self) -> bool {
        self.lock
            .as_ref()
            .is_some_and(|l| l.values().any(|e| matches!(e, Entry::Pinned(_))))
    }

    fn key(&self, name: &str) -> String {
        self.owner
            .as_ref()
            .map_or_else(|| name.to_owned(), |id| format!("{id}>{name}"))
    }

    fn entry(&self, name: &str) -> Option<&Entry> {
        let lock = self.lock.as_ref()?;
        lock.get(&self.key(name))
            .or_else(|| lock.get(name).filter(|e| matches!(e, Entry::Legacy(_))))
    }
}

fn manifest(root: &Path, target: Target) -> Result<PackageManifest> {
    let m = PackageManifest::read_source(&root.to_string_lossy(), target)?;
    m.validate()?;
    Ok(m)
}

/// Bare full versions are exact in Landmark. Ranges and prereleases use
/// the same SemVer rules for Git tags, installed packages and mirrors.
pub(crate) fn accepts(constraint: &str, v: &Version) -> Result<bool> {
    if let Ok(exact) = Version::parse(constraint) {
        return Ok(exact == *v);
    }
    let range = if constraint.is_empty() {
        VersionReq::STAR
    } else {
        VersionReq::parse(constraint).map_err(|e| format!("Unsupported version constraint: {e}"))?
    };
    Ok(range.matches(v))
}

fn validate_source(parent: &PackageManifest, d: &Dependency) -> Result<()> {
    let selectors = [&d.rev, &d.tag, &d.branch]
        .into_iter()
        .filter(|s| !s.is_empty())
        .count();
    if selectors > 1 || selectors > 0 && d.git.is_empty() || !d.git.is_empty() && !d.path.is_empty()
    {
        return Err(format!(
            "{} needs one source and at most one Git selector",
            d.name
        ));
    }
    if !d.version.is_empty() {
        accepts(&d.version, &Version::new(0, 0, 0))?;
    }
    if !d.git.is_empty() {
        git::validate(d, parent.resolution.remote)?;
    }
    if !d.path.is_empty() && parent.resolution.remote {
        return Err("Remote packages cannot request local path dependencies".into());
    }
    Ok(())
}

/// Search only well-formed release slots, ignoring staging and Git caches.
/// Break ties deterministically even if the filesystem enumerates out of order.
fn discover(base: &Path, d: &Dependency, target: Target) -> Result<Option<(Version, PathBuf)>> {
    let dir = base.join(&d.name);
    let entries = match fs::read_dir(&dir) {
        Ok(entries) => entries,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(None),
        Err(e) => return Err(e.to_string()),
    };
    let mut best = None;
    for entry in entries {
        let entry = entry.map_err(|e| e.to_string())?;
        let name = entry.file_name().to_string_lossy().into_owned();
        if !entry.file_type().map_err(|e| e.to_string())?.is_dir()
            || !(name.starts_with('v') || name.parse::<u64>().is_ok())
        {
            continue;
        }
        let Ok(m) = manifest(&entry.path(), target) else {
            continue;
        };
        let Ok(v) = Version::parse(&m.version) else {
            continue;
        };
        if cache::slot(m.version_code, &m.version)? != name
            || !accepts(&d.version, &v)?
            || m.check_dependency(d).is_err()
        {
            continue;
        }
        let candidate = (v, entry.path());
        if best.as_ref().is_none_or(|old| &candidate > old) {
            best = Some(candidate);
        }
    }
    Ok(best)
}

/// A supplied code always selects that exact directory. An omitted code
/// selects the highest matching release unless a lock has already chosen it.
fn local_slot(
    lib: &Path,
    mirror: Option<&Path>,
    d: &Dependency,
    target: Target,
    pin: Option<&Pin>,
) -> Result<PathBuf> {
    let (dest, source) = if let Some(slot) = d.version_code.map(|c| c.to_string()).or(pin
        .map(|p| cache::slot(p.version_code, &p.version))
        .transpose()?)
    {
        let rel = Path::new(&d.name).join(slot);
        (lib.join(&rel), mirror.map(|base| base.join(&rel)))
    } else {
        let local = discover(lib, d, target)?;
        let other = mirror
            .map(|base| discover(base, d, target))
            .transpose()?
            .flatten();
        match (local, other) {
            (Some((v, path)), Some((other, _))) if v >= other => return Ok(path),
            (Some((_, path)), None) => return Ok(path),
            (_, Some((_, source))) => (
                lib.join(&d.name).join(source.file_name().unwrap()),
                Some(source),
            ),
            _ => {
                return Err(format!(
                "No compatible installation of {}. Run lmc get with a package directory or mirror",
                d.name
            ))
            }
        }
    };
    if let Some(source) = source.filter(|_| !dest.exists()) {
        let m = manifest(&source, target)?;
        m.check_dependency(d)?;
        if dest.file_name().unwrap()
            != std::ffi::OsStr::new(&cache::slot(m.version_code, &m.version)?)
        {
            return Err(format!("Mirror slot mismatch for {}", d.name));
        }
        cache::publish(&source, &dest, pin.map(|p| p.sha256.as_str()))?;
    }
    Ok(dest)
}

/// Source identities keep separate repositories and commits out of each
/// other's namespaces, including branches that share a manifest version.
fn selected(
    parent: &PackageManifest,
    d: &Dependency,
    root: PathBuf,
    git: Option<(&str, &str)>,
) -> Result<ResolvedDependency> {
    let mut m = manifest(&root, parent.target)?;
    m.check_dependency(d)?;
    if !m.version.is_empty() || m.version_code.is_none() {
        Version::parse(&m.version).map_err(|e| format!("Invalid version for {}: {e}", m.name))?;
    }
    let mut identity = if let Some(code) = m.version_code {
        format!("{}@{code}-{}", m.name, m.version)
    } else {
        format!("{}@{}", m.name, m.version)
    };
    if let Some((repo, rev)) = git {
        identity.push_str(&format!("-git-{repo}-{rev}"));
    } else if !d.path.is_empty() {
        let logical = relative(&parent.resolution.project, &root);
        identity.push_str(&format!("-path-{}", digest(logical.as_bytes())));
    }
    m.resolution = Resolution {
        directory: root.clone(),
        project: parent.resolution.project.clone(),
        owner: Some(identity.clone()),
        lock: parent.resolution.lock.clone(),
        repository: git.map(|(repo, _)| repo.to_owned()),
        remote: parent.resolution.remote || git.is_some(),
    };
    Ok(ResolvedDependency {
        declaration: d.clone(),
        manifest: m,
        root: root.to_string_lossy().into_owned(),
        identity,
    })
}

/// Read an installed dependency without changing the project, cache or lock.
pub(crate) fn lookup(
    parent: &PackageManifest,
    lib: &Path,
    d: &Dependency,
) -> Result<ResolvedDependency> {
    validate_source(parent, d)?;
    let pin = match parent.resolution.entry(&d.name) {
        Some(Entry::Pinned(pin)) if pin.request == request(d) => Some(pin),
        Some(Entry::Pinned(_)) => {
            return Err(format!("{} declaration differs from lmk.lock", d.name))
        }
        None if parent.resolution.lock.is_some() => {
            return Err(format!("{} missing from lmk.lock", d.name))
        }
        _ => None,
    };
    let (root, source) = if !d.git.is_empty() || pin.is_some_and(|p| p.revision.is_some()) {
        let (repo, rev) = pin
            .and_then(|p| p.repository.as_deref().zip(p.revision.as_deref()))
            .ok_or_else(|| format!("Run lmc get to lock Git dependency {}", d.name))?;
        if !d.path.is_empty()
            || (!d.git.is_empty() && git::fingerprint(d)? != repo)
            || (!d.rev.is_empty() && !rev.eq_ignore_ascii_case(&d.rev))
        {
            return Err(format!("{} source differs from lmk.lock", d.name));
        }
        (git::slot(lib, d, repo, rev)?, Some((repo, rev)))
    } else if !d.path.is_empty() {
        (path_root(parent, d)?, None)
    } else {
        (local_slot(lib, None, d, parent.target, pin)?, None)
    };
    let item = selected(parent, d, root, source)?;
    if pin.is_some_and(|p| {
        p.identity != item.identity
            || p.version_code != item.manifest.version_code
            || p.version != item.manifest.version
    }) {
        return Err(format!("{} identity differs from lmk.lock", d.name));
    }
    Ok(item)
}

/// Express a canonical path relative to the project where possible. Two
/// different parents may both refer to "./vendor" without sharing a package.
fn relative(base: &Path, dest: &Path) -> String {
    let shared = base
        .components()
        .zip(dest.components())
        .take_while(|(a, b)| a == b)
        .count();
    let mut path = PathBuf::new();
    if shared == 0 {
        path.push(dest);
    } else {
        for _ in base.components().skip(shared) {
            path.push("..");
        }
        path.extend(dest.components().skip(shared));
    }
    if path.as_os_str().is_empty() {
        path.push(".");
    }
    path.to_string_lossy()
        .replace(std::path::MAIN_SEPARATOR, "/")
}

fn path_root(parent: &PackageManifest, d: &Dependency) -> Result<PathBuf> {
    parent
        .resolution
        .directory
        .join(&d.path)
        .canonicalize()
        .map_err(|e| format!("Cannot open local dependency {}: {e}", d.name))
}

/// Acquisition is deliberately unavailable to read-only graph traversal.
#[derive(Default)]
struct Options {
    mirror: Option<PathBuf>,
    registry: Option<String>,
    offline: bool,
    locked: bool,
    update: bool,
    names: HashSet<String>,
    /// Direct CLI additions have already discovered their package name.
    additions: BTreeMap<String, Pin>,
}

fn pin_for(item: &ResolvedDependency, revision: Option<String>) -> Result<Pin> {
    Ok(Pin {
        identity: item.identity.clone(),
        version: item.manifest.version.clone(),
        version_code: item.manifest.version_code,
        request: request(&item.declaration),
        repository: item.manifest.resolution.repository.clone(),
        sha256: cache::contents(Path::new(&item.root))?.1,
        revision,
    })
}

/// Only a package command can reach this function. Rehydrate a missing
/// checkout from its exact object, even when the advertised ref has moved.
fn acquire(
    parent: &PackageManifest,
    lib: &Path,
    d: &Dependency,
    options: &Options,
) -> Result<(ResolvedDependency, Pin)> {
    validate_source(parent, d)?;
    let previous = parent.resolution.entry(&d.name);
    let update = options.update && (options.names.is_empty() || options.names.contains(&d.name));
    let added = parent
        .resolution
        .owner
        .is_none()
        .then(|| options.additions.get(&d.name))
        .flatten();
    let pin = added.or_else(|| match previous {
        Some(Entry::Pinned(p)) if !update && p.request == request(d) => Some(p),
        _ => None,
    });
    if options.locked && pin.is_none() && !matches!(previous, Some(Entry::Legacy(_))) {
        return Err(format!("Missing or outdated lmk.lock entry for {}", d.name));
    }
    // A named release can come from a configured Git prefix. The first
    // resolution prefers local or mirror matches. Subsequent restores stay
    // with the original host, even if the environment changes.
    let old_repository = match previous {
        // A version edit on a name-only declaration still refers to the
        // same Git namespace. Never fall back to an unrelated local slot.
        Some(Entry::Pinned(p)) if d.git.is_empty() || p.request == request(d) => {
            p.repository.as_deref()
        }
        _ => None,
    };
    let named = d.git.is_empty()
        && d.path.is_empty()
        && d.version_code.is_none()
        && (old_repository.is_some()
            || (pin.is_none()
                && options.registry.is_some()
                && options.mirror.is_none()
                && discover(lib, d, parent.target)?.is_none()));
    let cached = pin
        .filter(|_| named)
        .and_then(|p| p.revision.as_deref().zip(p.repository.as_deref()))
        .map(|(rev, repo)| git::slot(lib, d, repo, rev).map(|path| (rev, path)))
        .transpose()?
        .filter(|(_, path)| path.exists());
    let (item, revision) = if let Some((rev, _)) = cached {
        (lookup(parent, lib, d)?, Some(rev.to_owned()))
    } else if !d.git.is_empty() || named {
        let mut remote = d.clone();
        if named {
            let base = options
                .registry
                .as_ref()
                .ok_or("Set LMK_REGISTRY to restore this Git dependency")?;
            remote.git = git::named(base, &d.name)?;
        }
        let repo = git::fingerprint(&remote)?;
        if old_repository.is_some_and(|previous| previous != repo) {
            return Err(format!("{} repository differs from lmk.lock", d.name));
        }
        let (root, rev) = git::acquire(lib, &remote, parent.target, pin, options.offline)?;
        (selected(parent, d, root, Some((&repo, &rev)))?, Some(rev))
    } else {
        let root = if !d.path.is_empty() {
            path_root(parent, d)?
        } else {
            local_slot(lib, options.mirror.as_deref(), d, parent.target, pin)?
        };
        (selected(parent, d, root, None)?, None)
    };
    let resolved = pin_for(&item, revision)?;
    // Never bless edits to a cached Git tree. Updating to the same commit
    // must also detect tampering. Path dependencies intentionally track edits.
    if let Some(Entry::Pinned(old)) = previous {
        if resolved.revision.is_some()
            && old.identity == resolved.identity
            && old.sha256 != resolved.sha256
        {
            return Err(format!("{} contents differ from lmk.lock", d.name));
        }
    }
    if let Some(expected) = pin {
        if (options.locked || resolved.revision.is_some()) && expected != &resolved {
            return Err(format!("{} contents differ from lmk.lock", d.name));
        }
    }
    Ok((item, resolved))
}

/// Check every edge, even when its destination has already been traversed.
/// Only expand a given source identity once to bound cycles and diamonds.
fn graph(
    root: &PackageManifest,
    lib: &Path,
    options: Option<&Options>,
) -> Result<(Lock, Vec<PathBuf>)> {
    root.validate()?;
    let legacy = options.is_none_or(|o| o.locked) && !root.resolution.versioned_edges();
    let mut result = Lock::new();
    let mut sources = vec![];
    let mut seen = HashSet::new();
    let mut queue = vec![root.clone()];
    while let Some(parent) = queue.pop() {
        for d in parent.dependencies.iter().chain(&parent.dev_dependencies) {
            let (item, pin) = if let Some(options) = options {
                acquire(&parent, lib, d, options)?
            } else {
                let item = lookup(&parent, lib, d)?;
                let revision = match parent.resolution.entry(&d.name) {
                    Some(Entry::Pinned(p)) => p.revision.clone(),
                    _ => None,
                };
                let pin = pin_for(&item, revision)?;
                (item, pin)
            };
            let (key, entry) = if legacy {
                if !d.git.is_empty() || !d.path.is_empty() {
                    return Err("Source requires a new lmk.lock".into());
                }
                (d.name.clone(), Entry::Legacy((pin.identity, pin.sha256)))
            } else {
                (parent.resolution.key(&d.name), Entry::Pinned(pin))
            };
            if result.get(&key).is_some_and(|prior| prior != &entry) {
                return Err(format!("Conflicting dependency versions for {}", d.name));
            }
            result.insert(key, entry);
            if seen.insert(item.identity) {
                if !d.path.is_empty() {
                    sources.push(Path::new(&item.root).join("src"));
                }
                queue.push(item.manifest);
            }
        }
    }
    Ok((result, sources))
}

/// Legacy, unlocked projects still support their installed SDK packages.
/// A Git import always requires a pin. The editor can use the verified path
/// roots as an explicit read allowlist alongside the SDK and package cache.
pub fn verified_paths(root: &Path, lib: &Path, manifest: &PackageManifest) -> Result<Vec<PathBuf>> {
    let mut m = manifest.clone();
    m.resolution = Resolution::load(root)?;
    if !manifest.resolution.directory.as_os_str().is_empty()
        && m.resolution.lock != manifest.resolution.lock
    {
        return Err("lmk.lock changed while loading the project".into());
    }
    let Some(lock) = m.resolution.lock.as_ref() else {
        if m.dependencies
            .iter()
            .chain(&m.dev_dependencies)
            .any(|d| !d.git.is_empty() || !d.path.is_empty())
        {
            return Err(
                "Run lmc get to create lmk.lock before building source dependencies".into(),
            );
        }
        return Ok(vec![]);
    };
    let (actual, paths) =
        graph(&m, lib, None).map_err(|e| format!("Cannot verify lmk.lock: {e}"))?;
    if &actual != lock.as_ref() {
        return Err(
            "Dependency contents differ from lmk.lock. Review changes before running lmc get"
                .into(),
        );
    }
    Ok(paths)
}

pub fn verify(root: &Path, lib: &Path, manifest: &PackageManifest) -> Result<()> {
    verified_paths(root, lib, manifest).map(|_| ())
}

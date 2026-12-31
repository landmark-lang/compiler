//! Git is a transport, not a build step. Fetch into a temporary bare
//! repository and materialize only ordinary blobs in the requested tree.
//! No checkout, filters, Git hooks or submodule commands are needed.
use super::*;
use std::io::{BufRead, BufReader, Read, Write};
use std::process::{Command, Stdio};
use url::Url;

const BAD_URL: &str = "Expected a credential-free HTTPS or SSH Git repository, or a local file URL";

/// Canonicalize common Git server forms. Keep credentials in the user's
/// credential manager or SSH agent, never in the manifest or diagnostics.
pub(super) fn address(input: &str) -> Result<String> {
    if input.chars().any(|c| c.is_control() || c.is_whitespace()) || input.contains('\\') {
        return Err(BAD_URL.into());
    }
    let expanded = if input.contains("://") {
        input.to_owned()
    } else if let Some((host, path)) = input
        .split_once(':')
        .filter(|(h, _)| h.contains('@') && !h.contains('/'))
    {
        format!("ssh://{host}/{}", path.trim_start_matches('/'))
    } else if input
        .split_once('/')
        .is_some_and(|(h, _)| h.contains('.') && h != "." && h != "..")
    {
        format!("https://{input}")
    } else {
        return Err(BAD_URL.into());
    };
    let url = Url::parse(&expanded).map_err(|_| BAD_URL)?;
    if url.password().is_some()
        || url.query().is_some()
        || url.fragment().is_some()
        || url.path().trim_matches('/').is_empty()
        || url.host_str().is_some_and(|h| h.starts_with('-'))
        || url.username().starts_with('-')
    {
        return Err(BAD_URL.into());
    }
    match url.scheme() {
        "https" if url.has_host() && url.username().is_empty() => {}
        "ssh" if url.has_host() => {}
        "file" if !url.has_host() && url.to_file_path().is_ok() => {}
        _ => return Err(BAD_URL.into()),
    }
    Ok(url.to_string())
}

fn oid(s: &str) -> bool {
    matches!(s.len(), 40 | 64) && s.bytes().all(|b| b.is_ascii_hexdigit())
}

pub(super) fn validate(d: &Dependency, remote: bool) -> Result<()> {
    let url = address(&d.git)?;
    if remote && url.starts_with("file:") {
        return Err("Remote packages cannot fetch local repositories".into());
    }
    if !d.rev.is_empty() && !oid(&d.rev) {
        return Err("Expected a full Git commit ID".into());
    }
    for name in [&d.branch, &d.tag].into_iter().filter(|s| !s.is_empty()) {
        if name.starts_with('-')
            || name.contains("..")
            || name.contains("@{")
            || name.ends_with('.')
            || name
                .split('/')
                .any(|p| p.is_empty() || p.starts_with('.') || p.ends_with(".lock"))
            || name
                .chars()
                .any(|c| c.is_control() || c.is_whitespace() || "~^:?*[\\".contains(c))
        {
            return Err("Invalid Git branch or tag".into());
        }
    }
    Ok(())
}

/// A registry is a Git namespace. Each package has its own version tags.
pub(super) fn named(prefix: &str, name: &str) -> Result<String> {
    address(&format!("{}/{}.git", prefix.trim_end_matches('/'), name))
}

pub(super) fn fingerprint(d: &Dependency) -> Result<String> {
    Ok(digest(address(&d.git)?.as_bytes()))
}

/// Even lockfile-supplied object names must be validated before path joins.
pub(super) fn slot(lib: &Path, d: &Dependency, repo: &str, rev: &str) -> Result<PathBuf> {
    if !oid(rev) || repo.len() != 64 || !oid(repo) {
        return Err("Invalid revision in lmk.lock".into());
    }
    Ok(lib.join(&d.name).join("git").join(repo).join(rev))
}

/// Configure a private, process-local remote. An address never appears in
/// argv, persisted Git config or a forwarded error. Git still uses normal
/// credential helpers and the user's SSH agent for private repositories.
fn command(dir: &Path, remote: Option<&str>) -> Command {
    let mut cmd = Command::new("git");
    cmd.current_dir(dir)
        .stdin(Stdio::null())
        .stderr(Stdio::null())
        .env("GIT_TERMINAL_PROMPT", "0")
        .env("GIT_NO_REPLACE_OBJECTS", "1")
        .env(
            "GIT_ALLOW_PROTOCOL",
            if remote.is_some_and(|s| s.starts_with("file:")) {
                "file"
            } else {
                "https:ssh"
            },
        )
        .args([
            "-c",
            "core.hooksPath=/dev/null",
            "-c",
            "fetch.fsckObjects=true",
            "-c",
            "submodule.recurse=false",
        ]);
    for k in [
        "GIT_DIR",
        "GIT_WORK_TREE",
        "GIT_INDEX_FILE",
        "GIT_COMMON_DIR",
        "GIT_OBJECT_DIRECTORY",
        "GIT_ALTERNATE_OBJECT_DIRECTORIES",
        "GIT_CONFIG_PARAMETERS",
        "GIT_CONFIG_COUNT",
    ] {
        cmd.env_remove(k);
    }
    for (k, _) in std::env::vars_os() {
        if k.to_string_lossy().starts_with("GIT_TRACE") {
            cmd.env_remove(k);
        }
    }
    if let Some(url) = remote {
        cmd.env("GIT_CONFIG_COUNT", "1")
            .env("GIT_CONFIG_KEY_0", "remote.landmark.url")
            .env("GIT_CONFIG_VALUE_0", url);
    }
    cmd
}

fn output(dir: &Path, remote: Option<&str>, args: &[&str]) -> Result<Vec<u8>> {
    let result = command(dir, remote)
        .args(args)
        .output()
        .map_err(|e| format!("Could not start Git: {e}"))?;
    if !result.status.success() {
        return Err(format!(
            "Git {} failed. Check the repository, ref and access credentials",
            args[0]
        ));
    }
    Ok(result.stdout)
}

/// Advertised annotated tags have a second, peeled object. Always pin the
/// commit, never the tag object. SemVer comparison must be numeric.
fn select(d: &Dependency, refs: &str) -> Result<(String, Option<Version>)> {
    let refs: BTreeMap<_, _> = refs
        .lines()
        .filter_map(|l| l.split_once('\t'))
        .filter(|(id, _)| oid(id))
        .map(|(id, name)| (name, id))
        .collect();
    let find = |name: &str| -> Result<String> {
        refs.get(format!("{name}^{{}}").as_str())
            .or_else(|| refs.get(name))
            .map(|id| id.to_ascii_lowercase())
            .ok_or("Git ref not found".into())
    };
    if !d.branch.is_empty() {
        return Ok((find(&format!("refs/heads/{}", d.branch))?, None));
    }
    if !d.tag.is_empty() {
        let release = Version::parse(d.tag.strip_prefix('v').unwrap_or(&d.tag)).ok();
        return Ok((find(&format!("refs/tags/{}", d.tag))?, release));
    }
    let mut best = None;
    for name in refs.keys() {
        let Some(tag) = name.strip_prefix("refs/tags/") else {
            continue;
        };
        let Ok(version) = Version::parse(tag.strip_prefix('v').unwrap_or(tag)) else {
            continue;
        };
        if accepts(&d.version, &version)? {
            let candidate = (version, *name);
            if best.as_ref().is_none_or(|old| &candidate > old) {
                best = Some(candidate);
            }
        }
    }
    if let Some((version, name)) = best {
        return Ok((find(name)?, Some(version)));
    }
    if d.version.is_empty() {
        return Ok((find("HEAD")?, None));
    }
    Err("No Git release satisfies the requested version".into())
}

/// Dependency archives contain only the manifest and source directory.
fn materialize(repo: &Path, commit: &str, root: &Path) -> Result<()> {
    fs::create_dir_all(root.join("src")).map_err(|e| e.to_string())?;
    export_files(repo, commit, root, &["config.json", "src"])
}

/// Use the object database directly so a repository cannot inject symbolic
/// links, special files, platform path aliases or checkout-time commands.
/// An empty selection copies the complete tree into the fresh destination.
fn export_files(repo: &Path, commit: &str, root: &Path, selection: &[&str]) -> Result<()> {
    let mut args = vec!["ls-tree", "-rz", "--full-tree", commit, "--"];
    args.extend_from_slice(selection);
    let tree = output(repo, None, &args)?;
    let mut blobs = command(repo, None)
        .args(["cat-file", "--batch"])
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .spawn()
        .map_err(|e| e.to_string())?;
    let result = (|| -> Result<()> {
        let mut input = blobs.stdin.take().unwrap();
        let mut reader = BufReader::new(blobs.stdout.take().unwrap());
        for record in tree.split(|b| *b == 0).filter(|s| !s.is_empty()) {
            let (meta, path) = std::str::from_utf8(record)
                .ok()
                .and_then(|s| s.split_once('\t'))
                .ok_or("Invalid Git tree path")?;
            let mut fields = meta.split_whitespace();
            if !matches!(fields.next(), Some("100644" | "100755")) || fields.next() != Some("blob")
            {
                return Err("Git packages can only contain ordinary files".into());
            }
            let id = fields
                .next()
                .filter(|s| oid(s))
                .ok_or("Invalid Git object")?;
            if (!selection.is_empty()
                && !selection.iter().any(|name| {
                    path == *name
                        || path
                            .strip_prefix(name)
                            .is_some_and(|rest| rest.starts_with('/'))
                }))
                || path.contains(['\\', ':'])
                || path.chars().any(char::is_control)
                || path.split('/').any(|p| {
                    p.is_empty() || p.ends_with(['.', ' ']) || p.eq_ignore_ascii_case(".git")
                })
            {
                return Err("Unsafe package path in Git tree".into());
            }
            let file = root.join(path);
            fs::create_dir_all(file.parent().unwrap()).map_err(|e| e.to_string())?;
            let mut dest = fs::File::create_new(file).map_err(|e| e.to_string())?;
            writeln!(input, "{id}").map_err(|e| e.to_string())?;
            let mut header = String::new();
            reader.read_line(&mut header).map_err(|e| e.to_string())?;
            let len = header
                .trim_end()
                .strip_prefix(&format!("{id} blob "))
                .and_then(|s| s.parse::<u64>().ok())
                .ok_or("Invalid Git blob")?;
            let mut end = [0u8];
            if std::io::copy(&mut reader.by_ref().take(len), &mut dest)
                .map_err(|e| e.to_string())?
                != len
                || reader.read_exact(&mut end).is_err()
                || end != [b'\n']
            {
                return Err("Incomplete Git blob".into());
            }
        }
        Ok(())
    })();
    if result.is_err() {
        let _ = blobs.kill();
    }
    let status = blobs.wait().map_err(|e| e.to_string())?;
    result?;
    if !status.success() {
        return Err("Could not read Git objects".into());
    }
    Ok(())
}

/// Fetch the SDK's stable branch into a disposable object store. Skip the
/// download when the installed revision matches the advertised commit.
/// The destination receives only source files, never the remote settings.
pub fn fetch_stable_snapshot(
    repository: &str,
    root: &Path,
    selection: &[&str],
    current: Option<&str>,
) -> Result<Option<String>> {
    let url = address(repository)?;
    let tmp = tempfile::tempdir().map_err(|e| e.to_string())?;
    let branch = "refs/heads/stable";
    if let Some(current) = current {
        let head = output(
            tmp.path(),
            Some(&url),
            &["ls-remote", "--quiet", "landmark", branch],
        )?;
        if String::from_utf8_lossy(&head).trim().split_once('\t') == Some((current, branch)) {
            return Ok(None);
        }
    }
    let revision = fetch(tmp.path(), &url, branch)?;
    export_files(&tmp.path().join("objects.git"), &revision, root, selection)?;
    Ok(Some(revision))
}

/// Fetch one advertised branch or pinned commit and resolve its commit ID.
fn fetch(dir: &Path, url: &str, reference: &str) -> Result<String> {
    let algo = if reference.len() == 64 {
        "--object-format=sha256"
    } else {
        "--object-format=sha1"
    };
    output(
        dir,
        None,
        &["init", "--quiet", "--bare", algo, "objects.git"],
    )?;
    let repo = dir.join("objects.git");
    output(
        &repo,
        Some(url),
        &[
            "fetch",
            "--quiet",
            "--no-tags",
            "--no-recurse-submodules",
            "--depth=1",
            "landmark",
            reference,
        ],
    )?;
    let got = output(
        &repo,
        None,
        &["rev-parse", "--verify", "FETCH_HEAD^{commit}"],
    )?;
    let revision = String::from_utf8_lossy(&got).trim().to_owned();
    if !oid(&revision) {
        return Err("Invalid Git commit ID".into());
    }
    Ok(revision)
}

/// Empty names are permitted only for a direct CLI addition. The package
/// declares its own name. Validate it before computing any cache destination.
pub(super) fn acquire(
    lib: &Path,
    d: &Dependency,
    target: Target,
    pin: Option<&Pin>,
    offline: bool,
) -> Result<(PathBuf, String)> {
    let url = address(&d.git)?;
    let pinned = pin
        .map(|p| p.revision.as_deref().ok_or("Missing revision in lmk.lock"))
        .transpose()?;
    if let Some(rev) = pinned {
        if !d.rev.is_empty() && !rev.eq_ignore_ascii_case(&d.rev) {
            return Err("Git revision differs from lmk.lock".into());
        }
        let root = slot(lib, d, &fingerprint(d)?, rev)?;
        if root.exists() {
            return Ok((root, rev.to_owned()));
        }
    }
    if offline {
        return Err("Git dependency is unavailable offline. Restore the locked cache first".into());
    }
    let tmp = tempfile::tempdir().map_err(|e| e.to_string())?;
    let dir = tmp.path();
    let (rev, release) = if let Some(rev) = pinned {
        (rev.to_owned(), None)
    } else if !d.rev.is_empty() {
        (d.rev.to_ascii_lowercase(), None)
    } else {
        let refs = output(
            dir,
            Some(&url),
            &[
                "ls-remote",
                "--quiet",
                "landmark",
                "HEAD",
                "refs/tags/*",
                "refs/heads/*",
            ],
        )?;
        select(d, &String::from_utf8_lossy(&refs))?
    };
    let repo = dir.join("objects.git");
    if fetch(dir, &url, &rev)? != rev {
        return Err("Git did not return the requested commit".into());
    }
    let tree = dir.join("package");
    materialize(&repo, &rev, &tree)?;
    let m = manifest(&tree, target)?;
    let v = Version::parse(&m.version).map_err(|e| format!("Invalid Git package version: {e}"))?;
    if release.is_some_and(|tag| tag != v) {
        return Err("Release tag disagrees with config.json version".into());
    }
    let mut actual = d.clone();
    if actual.name.is_empty() {
        actual.name = m.name.clone();
    }
    m.check_dependency(&actual)?;
    let dest = slot(lib, &actual, &fingerprint(d)?, &rev)?;
    cache::publish(&tree, &dest, pin.map(|p| p.sha256.as_str()))?;
    Ok((dest, rev))
}

/// Publishing a Git package means tagging the committed release. Compare
/// the installable snapshot with disk, including untracked source files,
/// before creating a tag. Pushing is a separate, explicit opt-in.
pub(super) fn publish(project: &Path, m: &PackageManifest, push: bool) -> Result<()> {
    m.validate()?;
    if m.private {
        return Err("Cannot publish a private package".into());
    }
    if m.dependencies
        .iter()
        .chain(&m.dev_dependencies)
        .any(|d| !d.path.is_empty() || d.git.starts_with("file:"))
    {
        return Err("A published package cannot depend on local paths".into());
    }
    let version = Version::parse(&m.version).map_err(|e| e.to_string())?;
    let target = if push { Some(address(&m.repo)?) } else { None };
    let tag = format!("v{version}");
    let dir = tempfile::tempdir().map_err(|e| e.to_string())?;
    let head = output(project, None, &["rev-parse", "--verify", "HEAD^{commit}"])?;
    let id = std::str::from_utf8(&head)
        .map_err(|_| "Invalid Git commit")?
        .trim();
    materialize(project, id, dir.path())?;
    if cache::contents(dir.path())?.1 != cache::contents(project)?.1 {
        return Err("Commit config.json and src before publishing".into());
    }
    let reference = format!("refs/tags/{tag}");
    if let Ok(existing) = output(
        project,
        None,
        &["rev-parse", "--verify", &format!("{reference}^{{commit}}")],
    ) {
        if existing != head {
            return Err("The release tag already points at another commit".into());
        }
    } else {
        output(project, None, &["tag", &tag, id])?;
    }
    if let Some(url) = target {
        output(
            project,
            Some(&url),
            &[
                "push",
                "--quiet",
                "--no-follow-tags",
                "landmark",
                &format!("{id}:{reference}"),
            ],
        )?;
    }
    eprintln!(
        "{} {tag} {}",
        m.name,
        if push { "published" } else { "tagged locally" }
    );
    Ok(())
}

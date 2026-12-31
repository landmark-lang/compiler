//! Local, disposable repositories exercise the real CLI and Git transport.
//! No network service, SDK, existing checkout or user Git configuration
//! is involved. Each process gets its own cache and a synthetic identity.
use landmark_frontend::{config::PackageManifest, packages};
use serde_json::{json, Value};
use std::{
    fs,
    path::{Path, PathBuf},
    process::{Command, Output},
};

struct Project {
    _temp: tempfile::TempDir,
    app: PathBuf,
    repo: PathBuf,
    cache: PathBuf,
}

fn isolated(tool: &str) -> Command {
    let mut command = Command::new(tool);
    command
        .env("GIT_CONFIG_NOSYSTEM", "1")
        .env(
            "GIT_CONFIG_GLOBAL",
            if cfg!(windows) { "NUL" } else { "/dev/null" },
        )
        .env_remove("LMK_REGISTRY")
        .env_remove("CC");
    command
}

fn success(output: Output) -> String {
    assert!(
        output.status.success(),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    String::from_utf8(output.stdout).unwrap().trim().to_owned()
}

impl Project {
    fn new() -> Self {
        let tmp = tempfile::tempdir().unwrap();
        let root = tmp.path().canonicalize().unwrap();
        let p = Self {
            app: root.join("app"),
            repo: root.join("pkg.git"),
            cache: root.join("lib"),
            _temp: tmp,
        };
        fs::create_dir_all(p.repo.join("src")).unwrap();
        fs::create_dir_all(p.app.join("src")).unwrap();
        fs::write(
            p.app.join("config.json"),
            r#"{"name":"demo","type":"app","custom":9}"#,
        )
        .unwrap();
        p.git(&["init", "--quiet", "-b", "main"]);
        p
    }

    fn git(&self, args: &[&str]) -> String {
        success(
            isolated("git")
                .current_dir(&self.repo)
                .args([
                    "-c",
                    "user.name=Fixture",
                    "-c",
                    "user.email=fixture@example.invalid",
                ])
                .args(args)
                .output()
                .unwrap(),
        )
    }

    fn commit(&self, v: &str) -> String {
        fs::write(
            self.repo.join("config.json"),
            json!({"name":"pkg","type":"library","version":v}).to_string(),
        )
        .unwrap();
        fs::write(self.repo.join("src/lib.lmk"), format!("// {v}\n")).unwrap();
        self.git(&["add", "config.json", "src"]);
        self.git(&["commit", "-qm", "fixture"]);
        self.git(&["rev-parse", "HEAD"])
    }

    fn cli(&self, args: &[&str]) -> Output {
        let result = isolated(env!("CARGO_BIN_EXE_lmc"))
            .current_dir(&self.app)
            .env("LMK_LIB", &self.cache)
            .args(args)
            .output()
            .unwrap();
        for text in [&result.stdout, &result.stderr] {
            assert!(!String::from_utf8_lossy(text).contains("file://"));
        }
        result
    }

    fn read(&self, file: &str) -> Value {
        serde_json::from_slice(&fs::read(self.app.join(file)).unwrap()).unwrap()
    }

    fn verify(&self) -> Result<(), String> {
        let m = PackageManifest::read_from(self.app.to_str().unwrap())?;
        packages::verify(&self.app, &self.cache, &m)
    }

    fn url(&self) -> String {
        url::Url::from_file_path(&self.repo).unwrap().to_string()
    }
}

/// Reading a new tag must be explicit. Restoring an empty cache consumes
/// the commit and SHA-256 fields even if the branch tip has moved.
#[test]
fn branch_restore_update_and_integrity() {
    let p = Project::new();
    let first = p.commit("1.0.0");
    success(p.cli(&["add", &p.url(), "--branch=main"]));
    let original = p.read("lmk.lock");
    assert_eq!(original["pkg"]["revision"], first);
    assert_eq!(original["pkg"]["sha256"].as_str().unwrap().len(), 64);
    assert!(!original.to_string().contains(&p.url()));
    let latest = p.commit("1.1.0");
    success(p.cli(&["get", "--locked", "--offline"]));
    fs::remove_dir_all(&p.cache).unwrap();
    assert!(!p.cli(&["get", "--locked", "--offline"]).status.success());
    success(p.cli(&["get", "--locked"]));
    p.verify().unwrap();
    assert_eq!(original, p.read("lmk.lock"));
    success(p.cli(&["update", "pkg"]));
    let lock = p.read("lmk.lock");
    assert_eq!(lock["pkg"]["revision"], latest);
    let manifest = PackageManifest::read_from(p.app.to_str().unwrap()).unwrap();
    let item = manifest.resolve(p.cache.to_str().unwrap(), "pkg").unwrap();
    fs::write(Path::new(&item.root).join("src/lib.lmk"), "// changed").unwrap();
    assert!(p.verify().unwrap_err().contains("lmk.lock"));
    assert!(!p.cli(&["get"]).status.success());
    assert_eq!(lock, p.read("lmk.lock"));
    fs::remove_dir_all(&p.cache).unwrap();
    let mut corrupt = lock;
    corrupt["pkg"]["sha256"] = json!("0".repeat(64));
    fs::write(p.app.join("lmk.lock"), corrupt.to_string()).unwrap();
    assert!(!p.cli(&["get", "--locked"]).status.success());
    assert!(!Path::new(&item.root).exists());
}

#[test]
fn tagged_releases_select_numerically_and_pin_without_codes() {
    let p = Project::new();
    p.commit("1.2.0");
    p.git(&["tag", "v1.2.0"]);
    let version = p.commit("1.10.0");
    p.git(&["tag", "-a", "1.10.0", "-m", "annotated"]);
    p.commit("2.0.0");
    p.git(&["tag", "v2.0.0"]);
    success(p.cli(&["add", "--dev", &format!("{}@^1", p.url())]));
    let config = p.read("config.json");
    assert_eq!(config["custom"], 9);
    assert_eq!(config["devDependencies"][0]["name"], "pkg");
    assert!(config["devDependencies"][0].get("versionCode").is_none());
    assert_eq!(p.read("lmk.lock")["pkg"]["revision"], version);
    p.verify().unwrap();
    success(p.cli(&["remove", "pkg"]));
    success(p.cli(&["add", "--git", &p.url(), "--tag=v1.2.0"]));
    assert_eq!(p.read("lmk.lock")["pkg"]["version"], "1.2.0");
    success(p.cli(&["remove", "pkg"]));
    success(p.cli(&["add", "pkg", "--git", &p.url(), "--rev", &version]));
    assert_eq!(p.read("lmk.lock")["pkg"]["revision"], version);
}

#[test]
fn local_publish_and_named_git_registry() {
    let p = Project::new();
    let rev = p.commit("0.4.0");
    success(p.cli(&["publish", "--path", p.repo.to_str().unwrap()]));
    assert_eq!(p.git(&["rev-parse", "refs/tags/v0.4.0^{commit}"]), rev);
    let base = url::Url::from_directory_path(p.repo.parent().unwrap()).unwrap();
    success(p.cli(&["add", "pkg@0.4.0", "--registry", base.as_str()]));
    p.verify().unwrap();
    fs::write(p.repo.join("src/lib.lmk"), "// dirty").unwrap();
    assert!(!p
        .cli(&["publish", "--path", p.repo.to_str().unwrap()])
        .status
        .success());
}

#[test]
fn rejected_selectors_and_trees_leave_project_unchanged() {
    let p = Project::new();
    p.commit("1.0.0");
    p.git(&["tag", "v1.1.0"]);
    let before = p.read("config.json");
    for bad in [
        vec!["--branch=main", "--tag=v1"],
        vec!["--rev=HEAD"],
        vec!["--tag=../bad"],
        vec!["--version=^1"],
    ] {
        let repo = p.url();
        let mut args = vec!["add", &repo];
        args.extend(bad);
        assert!(!p.cli(&args).status.success());
    }
    #[cfg(unix)]
    {
        std::os::unix::fs::symlink("../config.json", p.repo.join("src/link")).unwrap();
        p.commit("2.0.0");
        assert!(!p.cli(&["add", &p.url(), "--branch=main"]).status.success());
    }
    assert_eq!(p.read("config.json"), before);
    assert!(!p.app.join("lmk.lock").exists());
}

/// A semver-only mirror and an explicit legacy zero slot must coexist.
/// A later compatible installation cannot change an existing lock.
#[test]
fn optional_codes_and_mirror_pins() {
    let p = Project::new();
    let mirror = p.repo.join("mirror");
    let release = |v: &str, code: Option<u64>| {
        let slot = code.map_or_else(|| format!("v{v}"), |c| c.to_string());
        let dir = mirror.join("pkg").join(slot);
        fs::create_dir_all(dir.join("src")).unwrap();
        let mut m = json!({"name":"pkg","version":v});
        if let Some(code) = code {
            m["versionCode"] = json!(code);
        }
        fs::write(dir.join("config.json"), m.to_string()).unwrap();
    };
    release("1.0.0", Some(0));
    release("1.3.0", None);
    let get = ["get", "--from", mirror.to_str().unwrap()];
    fs::write(
        p.app.join("config.json"),
        r#"{"name":"demo","dependencies":[{"name":"pkg","version":"^1"}]}"#,
    )
    .unwrap();
    success(p.cli(&get));
    assert_eq!(p.read("lmk.lock")["pkg"]["version"], "1.3.0");
    release("1.4.0", Some(9));
    success(p.cli(&get));
    assert_eq!(p.read("lmk.lock")["pkg"]["version"], "1.3.0");
    success(p.cli(&["update", "--from", mirror.to_str().unwrap()]));
    assert_eq!(p.read("lmk.lock")["pkg"]["versionCode"], 9);
    fs::write(
        p.app.join("config.json"),
        r#"{"name":"demo","dependencies":[{"name":"pkg","versionCode":0}]}"#,
    )
    .unwrap();
    assert!(!p.cli(&["get", "--locked"]).status.success());
    success(p.cli(&get));
    assert_eq!(p.read("lmk.lock")["pkg"]["versionCode"], 0);
    p.verify().unwrap();
}

/// A bare manifest can use a Git namespace. Its lock remains usable with
/// neither the namespace setting nor the upstream repository available.
#[test]
fn registry_pin_restores_by_fingerprint() {
    let p = Project::new();
    p.commit("1.0.0");
    p.git(&["tag", "v1.0.0"]);
    fs::write(
        p.app.join("config.json"),
        r#"{"name":"app","dependencies":[{"name":"pkg","version":"^1"}]}"#,
    )
    .unwrap();
    let base = url::Url::from_directory_path(p.repo.parent().unwrap()).unwrap();
    success(p.cli(&["get", "--registry", base.as_str()]));
    success(p.cli(&["get", "--locked", "--offline"]));
    p.verify().unwrap();
    let lock = p.read("lmk.lock");
    assert!(!lock.to_string().contains("file:"));
    fs::remove_dir_all(&p.cache).unwrap();
    assert!(!p
        .cli(&["get", "--locked", "--registry", "forge.invalid/other"])
        .status
        .success());
    success(p.cli(&["get", "--locked", "--registry", base.as_str()]));
    assert_eq!(lock, p.read("lmk.lock"));
}

/// Exercise direct paths and nested releases through the real parser and
/// emitter. The two exports need distinct C symbols as well as distinct locks.
#[test]
fn two_transitive_releases_keep_independent_imports() {
    use landmark_frontend::{ast::AstArena, config::CompilerPaths, emitter, parser::Parser};
    let p = Project::new();
    let mirror = p.app.join("mirror");
    for (consumer, major) in [("left", 1), ("right", 2)] {
        let package = p.app.join(consumer);
        fs::create_dir_all(package.join("src")).unwrap();
        let config = json!({"name":consumer,"version":"0.1.0","dependencies":[{"name":"shared","version":format!("^{major}")}]});
        fs::write(package.join("config.json"), config.to_string()).unwrap();
        fs::write(
            package.join("src/lib.lmk"),
            format!(r#"import "shared:lib"; fn {consumer}(){{value();}}"#),
        )
        .unwrap();
        let release = mirror.join(format!("shared/v{major}.0.0"));
        fs::create_dir_all(release.join("src")).unwrap();
        fs::write(
            release.join("config.json"),
            json!({"name":"shared","version":format!("{major}.0.0")}).to_string(),
        )
        .unwrap();
        fs::write(
            release.join("src/lib.lmk"),
            format!("export fn value(){{}} // release {major}"),
        )
        .unwrap();
    }
    success(p.cli(&["add", "--from=mirror", "left", "right"]));
    p.verify().unwrap();
    assert_eq!(p.read("lmk.lock").as_object().unwrap().len(), 4);
    let main = p.app.join("src/main.lmk");
    fs::write(
        &main,
        r#"import "left:lib";import "right:lib";fn main(){left();right();}"#,
    )
    .unwrap();
    let root = p.app.to_str().unwrap();
    let m = PackageManifest::read_from(root).unwrap();
    let mut paths = CompilerPaths::from_root(root);
    paths.lib = p.cache.to_str().unwrap().into();
    fs::create_dir_all(p.app.join("std")).unwrap();
    fs::write(p.app.join("std/std.lmk"), "").unwrap();
    let mut parser = Parser::new_with_paths(root.to_owned(), m, paths);
    let mut arena = AstArena::new();
    let entry = parser
        .parse_file(&mut arena, main.to_str().unwrap(), true, "demo::main")
        .unwrap();
    assert!(
        parser.diagnostics.iter().all(|d| !d.is_error()),
        "{:?}",
        parser.diagnostics
    );
    emitter::emit(&mut arena, &parser.namespaces, entry, true, 0).unwrap();
    fs::write(p.app.join("left/src/lib.lmk"), "// new development version").unwrap();
    assert!(p.verify().is_err());
    success(p.cli(&["get"]));
    p.verify().unwrap();
}

/// A numeric lock written by an older compiler verifies without mutation.
#[test]
fn legacy_lock_compatibility() {
    let p = Project::new();
    p.commit("1.0.0");
    fs::write(
        p.repo.join("config.json"),
        r#"{"name":"pkg","versionCode":1,"version":"1.0.0"}"#,
    )
    .unwrap();
    success(p.cli(&["get", p.repo.to_str().unwrap()]));
    let pin = &p.read("lmk.lock")["pkg"];
    let legacy = json!({"pkg":[pin["identity"],pin["sha256"]]});
    fs::write(p.app.join("lmk.lock"), legacy.to_string()).unwrap();
    success(p.cli(&["get", "--locked", "--offline"]));
    p.verify().unwrap();
    assert_eq!(p.read("lmk.lock"), legacy);
}

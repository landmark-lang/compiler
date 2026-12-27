//! Drive the installed-style CLI on temporary sources without an SDK.
use std::{
    env, fs,
    path::{Path, PathBuf},
    process::{Command, Output},
};

struct Tree(PathBuf);

impl Tree {
    fn new(label: &str) -> Self {
        let root = env::temp_dir().join(format!("landmark fmt {label} {}", std::process::id()));
        fs::create_dir(&root).unwrap();
        Self(root)
    }

    fn write(&self, name: &str, source: &str) -> PathBuf {
        let path = self.0.join(name);
        fs::create_dir_all(path.parent().unwrap()).unwrap();
        fs::write(&path, source).unwrap();
        path
    }

    fn run(&self, cwd: &str, args: &[&str], status: i32) -> Output {
        let output = Command::new(env!("CARGO_BIN_EXE_lmc"))
            .env_remove("LMK_HOME")
            .env_remove("LMK_ROOT")
            .current_dir(self.0.join(cwd))
            .arg("fmt")
            .args(args)
            .output()
            .unwrap();
        assert_eq!(output.status.code(), Some(status), "{output:?}");
        output
    }
}

impl Drop for Tree {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

const DIRTY: &str = "fn f(){let s=\"🌊//{}\";}";
const CLEAN: &str = "fn f() {\n    let s = \"🌊//{}\";\n}\n";

#[test]
fn package_discovery_check_and_idempotent_write() {
    let t = Tree::new("project");
    t.write("config.json", r#"{"name":"app","type":"app"}"#);
    let entry = t.write("src/main.lmk", DIRTY);
    let helper = t.write("src/sub/other.landmark", DIRTY);
    let ignored = [
        "generated.lmk",
        "src/.private/example.lmk",
        "src/build/artifact.lmk",
        "src/vendor/dependency.lmk",
        "src/node_modules/test.lmk",
        "src/sub/readme.txt",
        "src/sub/project/src/main.lmk",
    ];
    for path in ignored {
        t.write(path, DIRTY);
    }
    t.write("src/sub/project/config.json", "{}");
    let check = t.run("", &["--check"], 1);
    assert_eq!(String::from_utf8(check.stdout).unwrap().lines().count(), 2);
    assert_eq!(fs::read_to_string(&entry).unwrap(), DIRTY);
    assert_eq!(fs::read_to_string(&helper).unwrap(), DIRTY);
    t.run("src/sub", &[], 0);
    for path in [&entry, &helper] {
        assert_eq!(fs::read_to_string(path).unwrap(), CLEAN);
    }
    for path in ignored {
        assert_eq!(fs::read_to_string(t.0.join(path)).unwrap(), DIRTY);
    }
    assert!(t.run("", &[], 0).stdout.is_empty());
    assert!(t.run("", &["--check"], 0).stdout.is_empty());
}

#[test]
fn explicit_targets_and_standard_library_root() {
    let t = Tree::new("targets");
    let entry = t.write("my std/std.lmk", "import \"std:lmk/core\";\r\n");
    let core = t.write("my std/lmk/core.lmk", "// note\r\nfn f(){}");
    let other = t.write("my std/lmk/ext/string.lmk", DIRTY);
    let result = t.run("", &["--path=my std", "lmk/core.lmk", "./lmk/core.lmk"], 0);
    assert_eq!(String::from_utf8(result.stdout).unwrap().lines().count(), 1);
    assert_eq!(
        fs::read_to_string(core).unwrap(),
        "// note\r\nfn f() {}\r\n"
    );
    assert_eq!(fs::read_to_string(&other).unwrap(), DIRTY);
    t.run("my std/lmk/ext", &[], 0);
    assert_eq!(fs::read_to_string(other).unwrap(), CLEAN);
    assert_eq!(
        fs::read_to_string(entry).unwrap(),
        "import \"std:lmk/core\";\r\n"
    );
    t.run("", &["--path", "my std", "--check"], 0);
}

#[test]
fn errors_do_not_rewrite_other_sources() {
    let t = Tree::new("errors");
    let valid = t.write("a.lmk", DIRTY);
    t.write("z.lmk", "fn z(){");
    t.write("text.txt", DIRTY);
    let failure = t.run("", &[], 1);
    let message = String::from_utf8(failure.stderr).unwrap();
    assert!(
        message.contains("z.lmk") && message.contains("Unclosed"),
        "{message}"
    );
    t.run("", &["--bogus"], 2);
    t.run("", &["--path="], 2);
    t.run("", &["text.txt"], 1);
    t.run("", &["missing.lmk"], 1);
    assert_eq!(fs::read_to_string(&valid).unwrap(), DIRTY);
    t.run("", &["a.lmk"], 0);
    assert_eq!(fs::read_to_string(valid).unwrap(), CLEAN);
}

#[cfg(unix)]
#[test]
fn traversal_skips_symlinks_and_preserves_file_mode() {
    use std::os::unix::fs::{symlink, PermissionsExt};
    let t = Tree::new("permissions");
    let source = t.write("tree/a.lmk", DIRTY);
    fs::set_permissions(&source, fs::Permissions::from_mode(0o750)).unwrap();
    let target = t.write("elsewhere/x.lmk", DIRTY);
    symlink(&target, t.0.join("tree/link.lmk")).unwrap();
    symlink(Path::new("../elsewhere"), t.0.join("tree/dir")).unwrap();
    t.run("", &["tree"], 0);
    assert_eq!(
        fs::metadata(source).unwrap().permissions().mode() & 0o777,
        0o750
    );
    assert_eq!(fs::read_to_string(target).unwrap(), DIRTY);
    t.run("", &["tree/link.lmk"], 1);
}

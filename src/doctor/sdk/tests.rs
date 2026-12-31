//! Disposable, local stable branches exercise the real Git transport and
//! filesystem rollback without contacting a remote service.
use super::*;
use std::process::Command;
use url::Url;

/// Create a commit with the current fixture contents and no user hooks.
fn commit(root: &Path) {
    let git = |args: &[&str]| {
        let result = Command::new("git")
            .current_dir(root)
            .env("GIT_CONFIG_NOSYSTEM", "1")
            .env(
                "GIT_CONFIG_GLOBAL",
                if cfg!(windows) { "NUL" } else { "/dev/null" },
            )
            .args([
                "-c",
                "user.name=Doctor",
                "-c",
                "user.email=doctor@example.invalid",
                "-c",
                "core.autocrlf=false",
                "-c",
                "core.hooksPath=/dev/null",
            ])
            .args(args)
            .output()
            .unwrap();
        assert!(result.status.success(), "git {} failed", args[0]);
    };
    if !root.join(".git").exists() {
        git(&["init", "-q", "-b", "stable"]);
    }
    git(&["add", "."]);
    git(&["commit", "-qm", "fixture"]);
}

/// Install an SDK pair and prove that bad updates, including a failed
/// native link, cannot replace either half or mix two releases.
#[test]
fn install_update_and_preserve_edits() -> Result<()> {
    let tmp = tempfile::tempdir()?;
    let home = tmp.path().join("install here");
    let std = tmp.path().join("stdlib");
    let runtime = tmp.path().join("runtime");
    fs::create_dir_all(home.join("std"))?;
    fs::create_dir(&std)?;
    fs::create_dir_all(runtime.join("include/lmk"))?;
    fs::create_dir(runtime.join("src"))?;
    fs::write(std.join("std.lmk"), "one")?;
    fs::write(std.join("core.lmk"), "")?;
    let abi = crate::doctor::SDK_ABI;
    fs::write(std.join("abi.version"), abi.to_string())?;
    fs::write(
        runtime.join("include/lmk/abi.h"),
        format!("#define LMK_SDK_ABI {abi}\n"),
    )?;
    fs::write(runtime.join("include/lmk/values.h"), "")?;
    fs::write(runtime.join("src/entry.c"), "one")?;
    fs::write(runtime.join("unused.txt"), "not in the SDK")?;
    commit(&std);
    commit(&runtime);
    let a = Url::from_directory_path(&std).unwrap();
    let b = Url::from_directory_path(&runtime).unwrap();
    let sources = [
        Component {
            repository: a.as_str(),
            ..COMPONENTS[0]
        },
        Component {
            repository: b.as_str(),
            ..COMPONENTS[1]
        },
    ];
    let paths = CompilerPaths::from_root(home.to_str().unwrap());
    let install_sdk = |update| install(&paths, update, &sources, |_| Ok(()));
    assert!(!install_sdk(false)?);
    assert!(!home.join("runtime/unused.txt").exists());
    assert!(!home.join("std/.git").exists());
    let check_pair = |expected: &str| {
        assert_eq!(
            fs::read_to_string(home.join("std/std.lmk")).unwrap(),
            expected
        );
        assert_eq!(
            fs::read_to_string(home.join("runtime/src/entry.c")).unwrap(),
            expected
        );
    };
    check_pair("one");
    assert!(!install_sdk(true)?);
    fs::write(std.join("std.lmk"), "two")?;
    fs::write(runtime.join("src/entry.c"), "two")?;
    fs::write(std.join("abi.version"), "0")?;
    commit(&std);
    commit(&runtime);
    assert!(!install_sdk(false)?);
    assert!(install_sdk(true).unwrap_err().to_string().contains("ABI"));
    check_pair("one");
    fs::write(std.join("abi.version"), abi.to_string())?;
    commit(&std);
    let bad_link = install(&paths, true, &sources, |candidate| {
        assert_ne!(candidate.root, paths.root);
        assert_ne!(candidate.std, paths.std);
        check_pair("one");
        Err("link failed".into())
    });
    assert_eq!(bad_link.unwrap_err().to_string(), "link failed");
    check_pair("one");
    assert!(install_sdk(true)?);
    check_pair("two");
    fs::write(home.join("std/std.lmk"), "local edit")?;
    assert!(install_sdk(true)
        .unwrap_err()
        .to_string()
        .contains("Local changes"));
    assert_eq!(fs::read_to_string(home.join("std/std.lmk"))?, "local edit");
    assert_eq!(fs::read_to_string(home.join("runtime/src/entry.c"))?, "two");
    Ok(())
}

/// Force the second rename to fail after the first directory was published.
#[test]
fn failed_swap_restores_both_originals() -> Result<()> {
    let home = tempfile::tempdir()?;
    let stage = tempfile::tempdir_in(home.path())?;
    for name in ["std", "runtime"] {
        fs::create_dir(home.path().join(name))?;
        fs::write(home.path().join(name).join("old"), "")?;
    }
    fs::create_dir(stage.path().join("std"))?;
    let changes = ["std", "runtime"].map(|name| (name, State::Missing, String::new()));
    assert!(publish(home.path(), stage, &changes).is_err());
    for name in ["std", "runtime"] {
        assert!(home.path().join(name).join("old").exists());
    }
    Ok(())
}

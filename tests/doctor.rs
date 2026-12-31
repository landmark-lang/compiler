//! Doctor CLI tests keep the host SDK, Git settings and shell profiles out of
//! the fixture. No network or installed C compiler is required.
use landmark_frontend::config::SDK_ABI;
use std::{fs, path::Path, process::Command};

/// Use explicit profiles and an absent CC so a diagnostic cannot accidentally
/// succeed via a different installed compiler.
fn doctor(home: &Path) -> Command {
    let mut cmd = Command::new(env!("CARGO_BIN_EXE_lmc"));
    cmd.arg("doctor")
        .env("HOME", home)
        .env("LMK_HOME", home.join("SDK"))
        .env("LMK_LIB", home.join("packages"))
        .env("CC", home.join("missing-cc"))
        .env_remove("ZDOTDIR")
        .env_remove("XDG_CONFIG_HOME");
    cmd
}

#[test]
fn invalid_options_and_offline_checks_do_not_write() {
    let dir = tempfile::tempdir().unwrap();
    let home = dir.path();
    for args in [
        vec!["--home", "relative"],
        vec!["--update", "--check"],
        vec!["--shell=unknown"],
        vec!["--no-env", "--shell", "bash"],
        vec!["--unexpected"],
    ] {
        assert_eq!(
            doctor(home).args(args).output().unwrap().status.code(),
            Some(2)
        );
    }
    assert!(doctor(home)
        .arg("--help")
        .output()
        .unwrap()
        .status
        .success());
    let result = doctor(home).arg("--check").output().unwrap();
    assert_eq!(result.status.code(), Some(1));
    assert!(String::from_utf8_lossy(&result.stderr).contains("missing-cc"));
    assert_eq!(fs::read_dir(home).unwrap().count(), 0);
}

/// Build an externally managed source layout so doctor must leave it alone.
fn unmanaged(home: &Path) {
    let sdk = home.join("SDK");
    for file in [
        "std/core.lmk",
        "std/std.lmk",
        "runtime/include/lmk/values.h",
        "runtime/src/entry.c",
    ] {
        let file = sdk.join(file);
        fs::create_dir_all(file.parent().unwrap()).unwrap();
        fs::write(file, "preserve").unwrap();
    }
    fs::write(sdk.join("std/abi.version"), SDK_ABI.to_string()).unwrap();
    fs::write(
        sdk.join("runtime/include/lmk/abi.h"),
        format!("#define LMK_SDK_ABI {SDK_ABI}"),
    )
    .unwrap();
}

#[test]
fn developer_trees_and_custom_lib_survive_missing_toolchain() {
    let dir = tempfile::tempdir().unwrap();
    let home = dir.path();
    unmanaged(home);
    let result = doctor(home)
        .args(["--update", "--no-env"])
        .output()
        .unwrap();
    assert_eq!(result.status.code(), Some(1));
    assert!(String::from_utf8_lossy(&result.stderr).contains("missing-cc"));
    for folder in ["SDK/bin", "packages"] {
        assert!(home.join(folder).is_dir());
    }
    assert!(home.join("SDK/.lmc-doctor.lock").is_file());
    assert!(!home.join("SDK/util").exists());
    assert!(!home.join("SDK/lib").exists());
    assert!(!home.join("SDK/std/.lmc-sdk.json").exists());
    assert_eq!(
        fs::read_to_string(home.join("SDK/std/std.lmk")).unwrap(),
        "preserve"
    );
    assert!(!home.join(".profile").exists());
}

/// Cargo installs the executable at <prefix>/bin/lmc. Locate the SDK from
/// that path even when Cargo's environment is absent in the next terminal.
#[test]
fn cargo_install_layout_needs_only_bin_lib_std_and_runtime() {
    let tmp = tempfile::tempdir().unwrap();
    let home = tmp.path();
    unmanaged(home);
    let root = home.join(".cargo");
    fs::rename(home.join("SDK"), &root).unwrap();
    fs::create_dir(root.join("bin")).unwrap();
    fs::create_dir(root.join("lib")).unwrap();
    let exe = root
        .join("bin")
        .join(format!("lmc{}", std::env::consts::EXE_SUFFIX));
    fs::copy(env!("CARGO_BIN_EXE_lmc"), &exe).unwrap();
    let result = Command::new(exe)
        .args(["doctor", "--check"])
        .current_dir(home)
        .env_remove("LMK_HOME")
        .env_remove("LMK_ROOT")
        .env_remove("LMK_LIB")
        .env_remove("CARGO_HOME")
        .env("CC", home.join("missing-cc"))
        .output()
        .unwrap();
    let errors = String::from_utf8_lossy(&result.stderr);
    // The stub SDK must pass directory and ABI checks before the missing
    // compiler is reported as the final error.
    assert_eq!(result.status.code(), Some(1));
    assert!(
        errors.lines().last().unwrap().contains("missing-cc"),
        "{errors}"
    );
    assert!(!root.join(".lmc-doctor.lock").exists());
    assert!(!root.join("util").exists());
}

/// Switching SDKs after loading a generated profile should not silently
/// keep the previous installation's default package cache.
#[test]
fn explicit_home_moves_only_the_default_cache() {
    let dir = tempfile::tempdir().unwrap();
    let home = dir.path();
    unmanaged(home);
    let old = home.join("old");
    for lib in [old.join("lib"), home.join("shared")] {
        let output = doctor(home)
            .env("LMK_HOME", &old)
            .env("LMK_LIB", &lib)
            .args(["--no-env", "--home"])
            .arg(home.join("SDK"))
            .output()
            .unwrap();
        assert_eq!(output.status.code(), Some(1));
        assert!(String::from_utf8_lossy(&output.stderr).contains("missing-cc"));
    }
    assert!(home.join("SDK/lib").is_dir());
    assert!(home.join("shared").is_dir());
    assert!(!old.exists());
}

/// Quote paths literally, load the block twice, and preserve unrelated user
/// content and permissions through subsequent runs.
#[cfg(unix)]
#[test]
fn shell_setup_is_idempotent() {
    use std::os::unix::fs::PermissionsExt;
    let tmp = tempfile::tempdir().unwrap();
    let home = tmp.path().join("O'Brien $(echo unsafe) $HOME");
    unmanaged(&home);
    let profile = home.join(".profile");
    fs::write(&profile, "# my profile").unwrap();
    fs::set_permissions(&profile, fs::Permissions::from_mode(0o640)).unwrap();
    for shell in ["bash", "zsh", "fish", "bash", "zsh", "fish"] {
        let result = doctor(&home).args(["--shell", shell]).output().unwrap();
        assert!(String::from_utf8_lossy(&result.stderr).contains("missing-cc"));
    }
    for file in [
        ".profile",
        ".bashrc",
        ".zshrc",
        ".config/fish/conf.d/landmark.fish",
    ] {
        let text = fs::read_to_string(home.join(file)).unwrap();
        assert_eq!(text.matches("# >>> lmc doctor >>>").count(), 1);
    }
    assert_eq!(
        fs::metadata(&profile).unwrap().permissions().mode() & 0o777,
        0o640
    );
    assert!(fs::read_to_string(&profile)
        .unwrap()
        .starts_with("# my profile\n"));
    let output = Command::new("/bin/sh").arg("-c")
        .arg(r#". "$HOME/.profile"; . "$HOME/.profile"; printf '%s\n' "$LMK_HOME" "$LMK_LIB" "$PATH""#)
        .env("HOME", &home).env("PATH", "/usr/bin:/bin").output().unwrap();
    assert!(output.status.success());
    let root = home.display();
    assert_eq!(
        String::from_utf8(output.stdout).unwrap(),
        format!("{root}/SDK\n{root}/packages\n{root}/SDK/bin:/usr/bin:/bin\n")
    );

    let broken = "# >>> lmc doctor >>>\n# unrelated user contents\n";
    fs::write(&profile, broken).unwrap();
    let result = doctor(&home).arg("--shell=sh").output().unwrap();
    assert!(String::from_utf8_lossy(&result.stderr).contains("markers"));
    assert_eq!(fs::read_to_string(profile).unwrap(), broken);
}

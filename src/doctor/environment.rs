//! Persist the SDK for future shells without executing user profiles or
//! interpolating installation paths into shell commands without quoting.
use super::{CompilerPaths, Result};

/// Update the current user's Windows environment without changing machine
/// settings. Read the raw PATH so references such as %USERPROFILE% survive.
#[cfg(windows)]
pub(super) fn configure(paths: &CompilerPaths, _: Option<&str>) -> Result<()> {
    let script = r#"
$ErrorActionPreference = 'Stop'
$key = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey('Environment')
$path = [string]$key.GetValue('Path', '', [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
$bin = Join-Path $env:LMK_HOME 'bin'
if (($path -split ';').TrimEnd('\') -notcontains $bin) {
    $next = if ($path) { "$bin;$path" } else { $bin }
    $key.SetValue('Path', $next, [Microsoft.Win32.RegistryValueKind]::ExpandString)
}
$key.Close()
[Environment]::SetEnvironmentVariable('LMK_HOME', $env:LMK_HOME, 'User')
[Environment]::SetEnvironmentVariable('LMK_LIB', $env:LMK_LIB, 'User')
"#;
    let status = std::process::Command::new("powershell.exe")
        .args(["-NoProfile", "-NonInteractive", "-Command", script])
        .env("LMK_HOME", &paths.root)
        .env("LMK_LIB", &paths.lib)
        .status()?;
    if !status.success() {
        return Err(
            "Cannot update the Windows user environment. Retry with --no-env to skip it".into(),
        );
    }
    println!("Configured the Windows user environment. Reopen the terminal and editor.");
    Ok(())
}

#[cfg(not(windows))]
use std::{
    env, fs,
    io::Write,
    path::{Path, PathBuf},
};

#[cfg(not(windows))]
const BEGIN: &str = "# >>> lmc doctor >>>";
#[cfg(not(windows))]
const END: &str = "# <<< lmc doctor <<<";

/// Shell single quotes must also protect dollars, backticks and whitespace.
/// Fish treats backslash specially inside single quotes, unlike POSIX shells.
#[cfg(not(windows))]
fn quote(value: &str, fish: bool) -> String {
    let escaped = if fish {
        value.replace('\\', "\\\\").replace('\'', "\\'")
    } else {
        value.replace('\'', "'\\''")
    };
    format!("'{escaped}'")
}

/// The PATH check also covers shells that load both login and interactive files.
#[cfg(not(windows))]
fn block(paths: &CompilerPaths, fish: bool) -> String {
    let home = quote(&paths.root, fish);
    let lib = quote(&paths.lib, fish);
    let body = if fish {
        format!("set -gx LMK_HOME {home}\nset -gx LMK_LIB {lib}\nif not contains -- \"$LMK_HOME/bin\" $PATH\n    set -gx PATH \"$LMK_HOME/bin\" $PATH\nend")
    } else {
        format!(
            r#"export LMK_HOME={home}
export LMK_LIB={lib}
case ":${{PATH-}}:" in
    *":$LMK_HOME/bin:"*) ;;
    *) export PATH="$LMK_HOME/bin${{PATH:+:$PATH}}" ;;
esac"#
        )
    };
    format!("{BEGIN}\n{body}\n{END}\n")
}

/// Preserve user text byte for byte outside a single recognized marker pair.
/// Refuse ambiguous or broken markers instead of swallowing unrelated lines.
#[cfg(not(windows))]
fn merge(original: &str, snippet: &str) -> Result<String> {
    let mut markers = Vec::new();
    let mut pos = 0;
    for line in original.split_inclusive('\n') {
        let text = line.trim_end_matches(['\n', '\r']);
        if text == BEGIN || text == END {
            markers.push((text, pos, pos + line.len()));
        }
        pos += line.len();
    }
    let newline = if original.contains("\r\n") {
        "\r\n"
    } else {
        "\n"
    };
    let block = snippet.replace('\n', newline);
    match markers.as_slice() {
        [] => {
            let separator = if original.is_empty() || original.ends_with('\n') {
                ""
            } else {
                newline
            };
            Ok(format!("{original}{separator}{block}"))
        }
        [(BEGIN, start, _), (END, _, end)] => Ok(format!(
            "{}{}{}",
            &original[..*start],
            block,
            &original[*end..]
        )),
        _ => Err("Incomplete or duplicate lmc doctor markers".into()),
    }
}

/// Atomically replace only changed profiles, keeping existing permissions and
/// following a dotfile symlink to its real file instead of replacing the link.
#[cfg(not(windows))]
fn write_profile(path: &Path, snippet: &str) -> Result<()> {
    let path = if path.is_symlink() {
        path.canonicalize()?
    } else {
        path.to_owned()
    };
    let parent = path.parent().ok_or("Missing profile directory")?;
    fs::create_dir_all(parent)?;
    let exists = path.try_exists()?;
    let before = if exists {
        fs::read_to_string(&path)?
    } else {
        String::new()
    };
    let after = merge(&before, snippet)?;
    if before == after {
        return Ok(());
    }
    let mut temp = tempfile::NamedTempFile::new_in(parent)?;
    temp.write_all(after.as_bytes())?;
    if exists {
        temp.as_file()
            .set_permissions(fs::metadata(&path)?.permissions())?;
        if fs::read_to_string(&path)? != before {
            return Err("Shell profile changed during setup".into());
        }
        temp.persist(&path)?;
    } else {
        temp.persist_noclobber(&path)?;
    }
    Ok(())
}

/// Choose the shell's actual startup file. Bash loads just the first
/// existing login profile, so creating a higher-priority one could hide it.
#[cfg(not(windows))]
pub(super) fn configure(paths: &CompilerPaths, shell: Option<&str>) -> Result<()> {
    let home = env::var_os("HOME")
        .map(PathBuf::from)
        .filter(|p| p.is_absolute())
        .ok_or("Set HOME or use --no-env")?;
    let login = env::var_os("SHELL").unwrap_or_else(|| "sh".into());
    let shell = shell
        .or_else(|| Path::new(&login).file_name()?.to_str())
        .unwrap_or("sh");
    let files = match shell {
        "zsh" => vec![env::var_os("ZDOTDIR")
            .map(PathBuf::from)
            .unwrap_or(home)
            .join(".zshrc")],
        "bash" => {
            let login = [".bash_profile", ".bash_login", ".profile"]
                .iter()
                .map(|name| home.join(name))
                .find(|path| path.is_file())
                .unwrap_or_else(|| home.join(".profile"));
            vec![home.join(".bashrc"), login]
        }
        "sh" | "dash" | "ksh" => vec![home.join(".profile")],
        "fish" => vec![env::var_os("XDG_CONFIG_HOME")
            .map(PathBuf::from)
            .unwrap_or_else(|| home.join(".config"))
            .join("fish/conf.d/landmark.fish")],
        _ => return Err(format!("Unsupported shell '{shell}'. Use --shell or --no-env").into()),
    };
    let snippet = block(paths, shell == "fish");
    for path in files {
        if !path.is_absolute() {
            return Err("Shell configuration directory must be absolute".into());
        }
        write_profile(&path, &snippet)
            .map_err(|e| format!("Cannot configure {}: {e}", path.display()))?;
        println!("Configured {}", path.display());
    }
    println!("Reopen your terminal and editor to pick up LMK_HOME, LMK_LIB and PATH.");
    Ok(())
}

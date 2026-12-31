//! Build targets are values shared by package resolution and constant evaluation.
//! Only CLI commands probe CC. Reading an editor workspace never runs build tools.
use super::{CInputs, PackageDependency, PackageManifest};
use serde::{Deserialize, Serialize};
use std::{env, ffi::OsString};

/// Select the same driver for target discovery, SDK checks and native builds.
/// Explicit CC values (including wrapper paths with spaces) are authoritative.
/// Some systems install Clang or GCC without providing a `cc` alias.
pub fn c_compiler() -> OsString {
    if let Some(cc) = env::var_os("CC") {
        return cc;
    }
    let path = env::var_os("PATH").unwrap_or_default();
    for name in ["cc", "clang", "gcc"] {
        let file = format!("{name}{}", env::consts::EXE_SUFFIX);
        if env::split_paths(&path).any(|dir| {
            let Ok(meta) = dir.join(&file).metadata() else {
                return false;
            };
            #[cfg(unix)]
            {
                use std::os::unix::fs::PermissionsExt;
                if meta.permissions().mode() & 0o111 == 0 {
                    return false;
                }
            }
            meta.is_file()
        }) {
            return name.into();
        }
    }
    "cc".into()
}

/// Canonical spellings used by both Landmark and config.json.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Target {
    pub os: &'static str,
    pub arch: &'static str,
    pub freestanding: bool,
}

impl Default for Target {
    fn default() -> Self {
        Self {
            os: std::env::consts::OS,
            arch: std::env::consts::ARCH,
            freestanding: false,
        }
    }
}

impl Target {
    /// The freestanding backend emits a Linux image even on a non-Linux host.
    pub const LINUX_ARM64: Self = Self {
        os: "linux",
        arch: "aarch64",
        freestanding: true,
    };

    /// Query predefined macros without compiling or executing a target binary.
    /// CC can select a different ABI, e.g. an x86_64 compiler on Apple Silicon.
    pub fn detect(freestanding: bool) -> Result<Self, String> {
        if freestanding {
            return Ok(Self::LINUX_ARM64);
        }
        let output = std::process::Command::new(c_compiler())
            .args(["-std=gnu17", "-dM", "-E", "-x", "c", "-"])
            .output()
            .map_err(|e| format!("Cannot query C compiler target: {e}"))?;
        if !output.status.success() {
            return Err(format!(
                "Cannot query C compiler target: {}",
                String::from_utf8_lossy(&output.stderr)
            ));
        }
        Self::from_macros(&String::from_utf8_lossy(&output.stdout))
    }

    fn from_macros(text: &str) -> Result<Self, String> {
        let defs: std::collections::HashMap<_, _> = text
            .lines()
            .filter_map(|line| {
                let mut words = line.strip_prefix("#define ")?.split_ascii_whitespace();
                Some((words.next()?, words.next().unwrap_or("")))
            })
            .collect();
        let select = |pairs: &[(&str, &'static str)]| {
            pairs
                .iter()
                .find_map(|(k, v)| defs.contains_key(k).then_some(*v))
        };
        let os = select(&[
            ("__ANDROID__", "android"),
            ("__linux__", "linux"),
            ("_WIN32", "windows"),
            ("__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__", "ios"),
            ("__APPLE__", "macos"),
            ("__FreeBSD__", "freebsd"),
            ("__OpenBSD__", "openbsd"),
            ("__NetBSD__", "netbsd"),
            ("__DragonFly__", "dragonfly"),
            ("__sun", "solaris"),
            ("__HAIKU__", "haiku"),
        ])
        .ok_or("Unsupported operating system reported by CC")?;
        let arch = select(&[
            ("__aarch64__", "aarch64"),
            ("__arm64__", "aarch64"),
            ("_M_ARM64", "aarch64"),
            ("__x86_64__", "x86_64"),
            ("_M_X64", "x86_64"),
            ("__i386__", "x86"),
            ("__arm__", "arm"),
            ("__powerpc64__", "powerpc64"),
            ("__powerpc__", "powerpc"),
            ("__s390x__", "s390x"),
            ("__mips64", "mips64"),
            ("__mips__", "mips"),
            ("__loongarch64", "loongarch64"),
            ("__sparc64__", "sparc64"),
        ])
        .or_else(|| match defs.get("__riscv_xlen") {
            Some(&"64") => Some("riscv64"),
            Some(&"32") => Some("riscv32"),
            _ => None,
        })
        .ok_or("Unsupported CPU architecture reported by CC")?;
        Ok(Self {
            os,
            arch,
            freestanding: false,
        })
    }
}

/// Matching entries append in source order so dependent archives retain link order.
#[derive(Debug, Default, Clone, Serialize, Deserialize)]
#[serde(default, rename_all = "camelCase", deny_unknown_fields)]
pub struct TargetInputs {
    pub os: Option<String>,
    pub arch: Option<String>,
    pub freestanding: Option<bool>,
    pub c: CInputs,
    pub dependencies: Vec<PackageDependency>,
    #[serde(alias = "dev")]
    pub dev_dependencies: Vec<PackageDependency>,
}

impl TargetInputs {
    /// All specified selectors must agree, including when editing dependencies.
    pub(crate) fn matches(&self, target: Target) -> bool {
        self.os.as_deref().is_none_or(|v| v == target.os)
            && self.arch.as_deref().is_none_or(|v| v == target.arch)
            && self.freestanding.is_none_or(|v| v == target.freestanding)
    }
}

impl PackageManifest {
    /// Select once, before resolving any dependencies or checking file existence.
    /// Inactive trees may be entirely absent from the build machine.
    pub fn for_target(mut self, target: Target) -> Result<Self, String> {
        self.target = target;
        for rule in std::mem::take(&mut self.targets) {
            if rule.os.is_none() && rule.arch.is_none() && rule.freestanding.is_none() {
                return Err("Each targets entry requires os, arch or freestanding".into());
            }
            if !rule.matches(target) {
                continue;
            }
            self.dependencies.extend(rule.dependencies);
            self.dev_dependencies.extend(rule.dev_dependencies);
            self.c.sources.extend(rule.c.sources);
            self.c.include_dirs.extend(rule.c.include_dirs);
            self.c.library_dirs.extend(rule.c.library_dirs);
            self.c.libraries.extend(rule.c.libraries);
        }
        Ok(self)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn target_comes_from_cc_and_selectors_intersect() {
        let target = Target::from_macros(
            "#define __linux__ 1\n#define __ANDROID__ 1\n#define __riscv_xlen 64",
        )
        .unwrap();
        assert_eq!((target.os, target.arch), ("android", "riscv64"));
        let manifest: PackageManifest = serde_json::from_value(serde_json::json!({"targets":[
            {"arch":"riscv64","os":"linux","c":{"sources":["wrong"]}},
            {"arch":"riscv64","c":{"sources":["first"]}},
            {"os":"android","freestanding":false,"c":{"sources":["second"]}}
        ]}))
        .unwrap();
        assert_eq!(
            manifest.for_target(target).unwrap().c.sources,
            ["first", "second"]
        );
    }
}

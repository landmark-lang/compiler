pub mod diagnostic;

use serde::{Deserialize, Serialize};

pub use diagnostic::{Diagnostic, DiagnosticDomain, DiagnosticSeverity};

// ── Compiler version constants ────────────────────────────────────────────────

pub const VERSION_CODE: u64 = 1;
pub const VERSION: &str = "0.0.1";

// ── Warning levels (matching Go `config.go`) ─────────────────────────────────

pub const WARNING_LEVEL_LOG: u8 = 0;
pub const WARNING_LEVEL_DEFAULT: u8 = 1;
pub const WARNING_LEVEL_PROBLEMS: u8 = 2;
pub const WARNING_LEVEL_NONE: u8 = 3;

// ── Directory layout ─────────────────────────────────────────────────────────

/// Resolved at runtime from the executable path (mirrors `configureDirectories`
/// in `main.go`).
#[derive(Debug, Clone, Default)]
pub struct CompilerPaths {
    pub root: String,
    pub std: String,
    pub lib: String,
    pub util: String,
}

impl CompilerPaths {
    /// Derive all sub-paths from the root (mirrors `configureDirectories`).
    pub fn from_root(root: impl Into<String>) -> Self {
        let root = root.into();
        let std = root.clone() + "/std";
        let lib = root.clone() + "/lib";
        let util = root.clone() + "/util";
        Self {
            root,
            std,
            lib,
            util,
        }
    }
}

// ── Build session configuration ───────────────────────────────────────────────

#[derive(Debug, Clone)]
pub struct BuildConfig {
    pub working_directory: String,
    pub debug_mode: bool,
    pub optimization: Option<u8>,
    pub sanitize: bool,
    pub warning_level: u8,
    pub paths: CompilerPaths,
}

impl BuildConfig {
    pub fn new(working_directory: impl Into<String>, paths: CompilerPaths) -> Self {
        Self {
            working_directory: working_directory.into(),
            debug_mode: false,
            optimization: None,
            sanitize: false,
            warning_level: WARNING_LEVEL_DEFAULT,
            paths,
        }
    }
}

// ── Package manifest types ────────────────────────────────────────────────────

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
#[serde(default, rename_all = "camelCase")]
pub struct PackageLicense {
    pub name: String,
    pub file: String,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
#[serde(default)]
pub struct CompilerVersionRequirement {
    pub min: u64,
    pub max: u64,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
#[serde(default, rename_all = "camelCase")]
pub struct PackageDistribution {
    pub name: String,
    pub includes: Vec<String>,
    pub excludes: Vec<String>,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
#[serde(default, rename_all = "camelCase")]
pub struct PackageDependency {
    pub name: String,
    pub version: String,
    pub version_code: u64,
    pub dist: String,
}

/// Mirrors `LmkPackageManifest` from `config.go`.  Deserialized from
/// `config.json` in the project root.
#[derive(Debug, Clone, Serialize, Deserialize, Default)]
#[serde(default, rename_all = "camelCase")]
pub struct PackageManifest {
    pub name: String,
    pub pretty_name: String,
    pub version: String,
    /// `"app"` | `"library"` | `"plugin"`
    pub r#type: String,
    pub version_code: u64,
    pub description: String,
    pub author: String,
    pub private: bool,
    pub repo: String,
    pub docs: String,
    pub license: PackageLicense,
    pub lmk: CompilerVersionRequirement,
    pub dependencies: Vec<PackageDependency>,
    #[serde(alias = "dev")]
    pub dev_dependencies: Vec<PackageDependency>,
    pub dist: Vec<PackageDistribution>,
}

impl PackageManifest {
    pub fn get_dependency(&self, name: &str) -> Option<&PackageDependency> {
        self.dependencies.iter().find(|d| d.name == name)
    }

    pub fn get_dev_dependency(&self, name: &str) -> Option<&PackageDependency> {
        self.dev_dependencies.iter().find(|d| d.name == name)
    }

    /// Read a `config.json` from the project root.  Returns a diagnostic on
    /// failure so the caller can decide whether to abort.
    pub fn read_from(project_root: &str) -> Result<Self, String> {
        let path = format!("{}/config.json", project_root);
        let data = std::fs::read_to_string(&path)
            .map_err(|e| format!("Cannot read manifest at '{}': {}", path, e))?;
        serde_json::from_str(&data).map_err(|e| format!("Malformed manifest at '{}': {}", path, e))
    }
}

/// An installed package together with the requested constraint and versioned namespace identity.
#[derive(Debug)]
pub struct ResolvedDependency {
    pub declaration: PackageDependency,
    pub manifest: PackageManifest,
    pub root: String,
    pub identity: String,
}
impl PackageManifest {
    /// Reject unsafe path components and duplicate names across normal and development dependencies.
    pub fn validate(&self) -> Result<(), String> {
        if self.lmk.min > VERSION_CODE || (self.lmk.max != 0 && self.lmk.max < VERSION_CODE) {
            return Err(format!(
                "{} requires compiler compatibility {} through {}, found {VERSION_CODE}",
                self.name, self.lmk.min, self.lmk.max
            ));
        }
        let mut seen = std::collections::HashSet::new();
        for name in std::iter::once(&self.name).chain(
            self.dependencies
                .iter()
                .chain(&self.dev_dependencies)
                .map(|d| &d.name),
        ) {
            if name.is_empty()
                || !name
                    .bytes()
                    .all(|c| c.is_ascii_alphanumeric() || matches!(c, b'-' | b'_'))
            {
                return Err(format!("Invalid package name '{name}'"));
            }
            if !seen.insert(name) {
                return Err(format!("Duplicate dependency '{name}'"));
            }
        }
        Ok(())
    }
    /// Select an installed package by version code and verify the manifest.
    /// A complete version denotes an exact match. Other version strings use
    /// SemVer requirements. Include both code and version in import identity.
    pub fn resolve(&self, lib: &str, name: &str) -> Result<ResolvedDependency, String> {
        self.validate()?;
        let d = self
            .get_dependency(name)
            .or_else(|| self.get_dev_dependency(name))
            .ok_or_else(|| format!("Unknown dependency '{name}'"))?;
        let root = format!("{lib}/{name}/{}", d.version_code);
        let m = Self::read_from(&root)?;
        m.validate()?;
        if m.name != name || m.version_code != d.version_code {
            return Err(format!("Manifest identity mismatch for {name} at {root}"));
        }
        if !d.version.is_empty() {
            let v = semver::Version::parse(&m.version)
                .map_err(|e| format!("Invalid installed version for {name}: {e}"))?;
            let matches = match semver::Version::parse(&d.version) {
                Ok(exact) => v == exact,
                Err(_) => semver::VersionReq::parse(&d.version)
                    .map_err(|e| format!("Unsupported version constraint for {name}: {e}"))?
                    .matches(&v),
            };
            if !matches {
                return Err(format!("{name} requires {}, found {v}", d.version));
            }
        }
        if !d.dist.is_empty()
            && !m.dist.is_empty()
            && !m.dist.iter().any(|dist| dist.name == d.dist)
        {
            return Err(format!("Missing distribution {} for {name}", d.dist));
        }
        let identity = format!("{}@{}-{}", name, m.version_code, m.version);
        Ok(ResolvedDependency {
            declaration: d.clone(),
            manifest: m,
            root,
            identity,
        })
    }
}
impl BuildConfig {
    /// An explicit optimization level overrides the profile default.
    pub fn level(&self) -> u8 {
        self.optimization
            .unwrap_or(if self.debug_mode { 0 } else { 3 })
    }
}

/// Generated code, the native headers and the standard library form a
/// single SDK. Keep this version separate from the package language level.
pub const SDK_ABI: u32 = 3;
impl CompilerPaths {
    pub fn check_abi(&self) -> Result<(), String> {
        for (file, prefix) in [
            (format!("{}/abi.version", self.std), ""),
            (
                format!("{}/runtime/include/lmk/abi.h", self.root),
                "#define LMK_SDK_ABI ",
            ),
        ] {
            let data = std::fs::read_to_string(&file)
                .map_err(|e| format!("Cannot check SDK ABI at {file}: {e}"))?;
            let found = data
                .lines()
                .find_map(|s| s.strip_prefix(prefix)?.trim().parse::<u32>().ok());
            if found != Some(SDK_ABI) {
                return Err(format!(
                    "Incompatible SDK ABI in {file}. Expected {SDK_ABI}"
                ));
            }
        }
        Ok(())
    }
}

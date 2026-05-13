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
    pub warning_level: u8,
    pub paths: CompilerPaths,
}

impl BuildConfig {
    pub fn new(working_directory: impl Into<String>, paths: CompilerPaths) -> Self {
        Self {
            working_directory: working_directory.into(),
            debug_mode: false,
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

pub mod diagnostic;
mod target;
pub use target::{c_compiler, Target, TargetInputs};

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
    /// Select the static Linux ARM64 image and restricted lowering rules.
    pub freestanding: bool,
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
            freestanding: false,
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
    /// A legacy storage slot. Omission enables SemVer selection. Zero is a real slot.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub version_code: Option<u64>,
    pub dist: String,
    /// Git selectors are mutually exclusive. With no selector, use release tags.
    #[serde(skip_serializing_if = "String::is_empty")]
    pub git: String,
    #[serde(skip_serializing_if = "String::is_empty")]
    pub tag: String,
    #[serde(skip_serializing_if = "String::is_empty")]
    pub branch: String,
    #[serde(alias = "revision", skip_serializing_if = "String::is_empty")]
    pub rev: String,
    /// Development checkout relative to the declaring manifest.
    #[serde(skip_serializing_if = "String::is_empty")]
    pub path: String,
}

/// Implicit imports for one package. Dependencies keep their own selection.
#[derive(Debug, Default, Copy, Clone, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum Prelude {
    /// Full standard library prelude, including the task and I/O APIs.
    #[default]
    Hosted,
    /// Data types, arena operations and traits without hosted services.
    Core,
}

impl Prelude {
    /// SDK entry module shared by parsing and editor completion.
    pub fn module(self) -> &'static str {
        match self {
            Self::Hosted => "std",
            Self::Core => "core",
        }
    }
}

/// Host C inputs for this package. Paths are relative to the package
/// directory. Keep these as data rather than accepting shell command lines.
#[derive(Debug, Clone, Default, Serialize, Deserialize)]
#[serde(default, rename_all = "camelCase", deny_unknown_fields)]
pub struct CInputs {
    /// Translation units to compile with the package's optimization and sanitizers.
    pub sources: Vec<String>,
    /// Additional header search paths for this package and its adapters only.
    pub include_dirs: Vec<String>,
    /// Package directories searched for libraries at final link time.
    pub library_dirs: Vec<String>,
    /// Linker inputs in order. Strings preserve the platform's default -l search.
    pub libraries: Vec<LinkLibrary>,
}

impl CInputs {
    /// The freestanding backend cannot consume any hosted package inputs.
    pub fn is_empty(&self) -> bool {
        self.sources.is_empty()
            && self.include_dirs.is_empty()
            && self.library_dirs.is_empty()
            && self.libraries.is_empty()
    }
}

/// An exact link mode never falls back to a library of the opposite kind.
#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(
    untagged,
    deny_unknown_fields,
    expecting = "Expected a library name or an object with kind 'static' or 'dynamic' and exactly one of name or path"
)]
pub enum LinkLibrary {
    Name(String),
    File { kind: LinkKind, path: String },
    Search { kind: LinkKind, name: String },
}

#[derive(Debug, Clone, Copy, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "lowercase")]
pub enum LinkKind {
    Static,
    Dynamic,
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
    /// A legacy storage slot. Omission enables SemVer selection. Zero is a real slot.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub version_code: Option<u64>,
    pub description: String,
    pub author: String,
    pub private: bool,
    /// Optional imports for the host C ABI.
    pub c: CInputs,
    /// Conditional package and native inputs, consumed at manifest load time.
    pub targets: Vec<TargetInputs>,
    #[serde(skip)]
    pub target: Target,
    /// The root project's lock follows imports across package boundaries.
    #[serde(skip)]
    pub resolution: crate::packages::Resolution,
    /// Defaults to the hosted SDK for existing packages.
    pub prelude: Prelude,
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
        Self::read_for(project_root, Target::default())
    }

    /// Load a root or installed package using the same target as its importer.
    pub fn read_for(project_root: &str, target: Target) -> Result<Self, String> {
        let mut manifest = Self::read_source(project_root, target)?;
        manifest.resolution = crate::packages::Resolution::load(project_root.as_ref())?;
        Ok(manifest)
    }

    /// Imports share the consumer's lock. A publisher's own lock applies
    /// only when that package itself is the root of a build.
    pub(crate) fn read_source(project_root: &str, target: Target) -> Result<Self, String> {
        let path = format!("{}/config.json", project_root);
        let data = std::fs::read_to_string(&path)
            .map_err(|e| format!("Cannot read manifest at '{}': {}", path, e))?;
        serde_json::from_str::<Self>(&data)
            .map_err(|e| format!("Malformed manifest at '{}': {}", path, e))?
            .for_target(target)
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
            // The std namespace alone may map trusted runtime intrinsics.
            if name.eq_ignore_ascii_case("std") {
                return Err("The std package name is reserved for the SDK".into());
            }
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
    /// Read an already selected dependency. This path is shared by the
    /// editor and compiler and never contacts a package host.
    /// A complete version denotes an exact match. Other version strings use
    /// SemVer requirements. Include both code and version in import identity.
    pub fn resolve(&self, lib: &str, name: &str) -> Result<ResolvedDependency, String> {
        self.validate()?;
        let d = self
            .get_dependency(name)
            .or_else(|| self.get_dev_dependency(name))
            .ok_or_else(|| format!("Unknown dependency '{name}'"))?;
        crate::packages::lookup(self, lib.as_ref(), d)
    }

    /// Verify the manifest at a selected slot before exposing its source.
    pub(crate) fn check_dependency(&self, d: &PackageDependency) -> Result<(), String> {
        let m = self;
        let name = &d.name;
        m.validate()?;
        if m.name != *name || d.version_code.is_some() && m.version_code != d.version_code {
            return Err(format!("Manifest identity mismatch for {name}"));
        }
        if !d.version.is_empty() {
            let v = semver::Version::parse(&m.version)
                .map_err(|e| format!("Invalid installed version for {name}: {e}"))?;
            if !crate::packages::accepts(&d.version, &v)? {
                return Err(format!("{name} requires {}, found {v}", d.version));
            }
        }
        if !d.dist.is_empty()
            && !m.dist.is_empty()
            && !m.dist.iter().any(|dist| dist.name == d.dist)
        {
            return Err(format!("Missing distribution {} for {name}", d.dist));
        }
        Ok(())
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
pub const SDK_ABI: u32 = 5;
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

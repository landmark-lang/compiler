//! Compile each package's declared C sources independently. Always rebuild
//! these inputs, including header probes, so changes to transitive headers
//! cannot be hidden by the runtime or generated-object caches.
use super::{cc, run, BuildConfig, Path, PathBuf};
use crate::{
    config::{CInputs, LinkKind, LinkLibrary, PackageManifest, Target},
    ffi::Bridge,
};
use std::{ffi::OsString, fs, path::Component};

/// Only these object paths and linker arguments enter the final artifact.
#[derive(Default)]
pub struct ForeignInputs {
    pub(super) target: Target,
    pub(super) objects: Vec<PathBuf>,
    pub(super) link: Vec<OsString>,
    /// Repeated libraries preserve link order but share one loader search path.
    run_paths: std::collections::HashSet<PathBuf>,
}

/// Native sources stay inside the package even when an application also
/// refers to preinstalled headers and libraries by absolute path.
#[derive(Clone, Copy)]
enum Input {
    Source,
    Directory,
    Library,
}

/// Only the root project may name absolute SDK directories or libraries.
/// Relative inputs must remain inside their package, including symlinks. The
/// package mirror and lock cover only files below src in installed libraries.
fn resolve(root: &Path, path: &str, kind: Input, dependency: bool) -> Result<PathBuf, String> {
    let input = Path::new(path);
    let external = !dependency && !matches!(kind, Input::Source) && input.is_absolute();
    if !external
        && (path.is_empty()
            || !input
                .components()
                .all(|c| matches!(c, Component::Normal(_) | Component::CurDir)))
    {
        return Err(format!("Expected a package-relative C path: {path}"));
    }
    let full = root
        .join(input)
        .canonicalize()
        .map_err(|e| format!("C input {path}: {e}"))?;
    let base = if dependency {
        root.join("src")
    } else {
        root.to_owned()
    };
    let valid = match kind {
        Input::Directory => full.is_dir(),
        Input::Library => full.is_file(),
        Input::Source => full.is_file() && full.extension().is_some_and(|ext| ext == "c"),
    };
    if !valid || (!external && !full.starts_with(base)) {
        return Err(format!("Invalid C input {path} in {}", root.display()));
    }
    Ok(full)
}

impl ForeignInputs {
    /// Compile with package-local includes. A dependency's search directories
    /// must never change the header selected for the importing application.
    pub(crate) fn compile(
        config: &BuildConfig,
        work: &Path,
        main: &PackageManifest,
        dependencies: &[(String, CInputs)],
        bridges: &[Bridge],
    ) -> Result<Self, String> {
        let mut result = Self {
            target: main.target,
            ..Default::default()
        };
        let mut pending = bridges
            .iter()
            .map(|b| {
                let path = Path::new(&b.source)
                    .canonicalize()
                    .map_err(|e| format!("{}: {e}", b.source))?;
                Ok((path, b))
            })
            .collect::<Result<Vec<_>, String>>()?;
        let packages = std::iter::once((&config.working_directory, &main.c))
            .chain(dependencies.iter().map(|(root, c)| (root, c)));
        for (index, (root, inputs)) in packages.enumerate() {
            let root = Path::new(root).canonicalize().map_err(|e| e.to_string())?;
            let mut includes = Vec::new();
            for path in &inputs.include_dirs {
                includes.push(resolve(&root, path, Input::Directory, index != 0)?);
            }
            let mut units = vec![];
            for path in &inputs.sources {
                let file = resolve(&root, path, Input::Source, index != 0)?;
                if units.contains(&file) {
                    return Err(format!("Duplicate C source: {path}"));
                }
                units.push(file);
            }
            let first_adapter = units.len();
            // Each adapter has just its own header, so incompatible declarations
            // cannot accidentally resolve via another binding's includes.
            let mut remaining = vec![];
            for (source, bridge) in pending {
                if source.starts_with(root.join("src")) {
                    let file = work.join(format!("{}.c", bridge.name));
                    fs::write(&file, &bridge.unit).map_err(|e| e.to_string())?;
                    units.push(file);
                } else {
                    remaining.push((source, bridge));
                }
            }
            pending = remaining;
            for (i, unit) in units.into_iter().enumerate() {
                let output = work.join(format!("foreign_{}.o", result.objects.len()));
                let mut cmd = cc(config);
                // An old-style unprototyped declaration can otherwise match
                // several incompatible function types in a generic selection.
                if i >= first_adapter {
                    cmd.arg("-Werror=strict-prototypes");
                }
                for include in &includes {
                    cmd.arg("-I").arg(include);
                }
                run(cmd.arg("-c").arg(unit).arg("-o").arg(&output))?;
                result.objects.push(output);
            }
            let mut dirs = vec![];
            for path in &inputs.library_dirs {
                let dir = resolve(&root, path, Input::Directory, index != 0)?;
                result.link.push("-L".into());
                result.link.push(dir.clone().into_os_string());
                dirs.push(dir);
            }
            for library in &inputs.libraries {
                result.library(config, &root, index != 0, &dirs, library)?;
            }
        }
        if let Some((source, _)) = pending.first() {
            return Err(format!("No package owns C binding in {}", source.display()));
        }
        Ok(result)
    }
}

/// Keep the legacy -l form free of driver options and directory traversal.
fn library_name(name: &str) -> Result<(), String> {
    if !name.starts_with(|c: char| c.is_ascii_alphanumeric() || c == '_')
        || !name
            .bytes()
            .all(|b| b.is_ascii_alphanumeric() || b"_.+-".contains(&b))
    {
        return Err(format!("Invalid C library name: {name}"));
    }
    Ok(())
}

/// Ask for one filename, preserving package search order. CC knows its own
/// multilib paths. Never pass a bare -l flag when an exact kind was requested.
fn search(
    config: &BuildConfig,
    target: Target,
    dirs: &[PathBuf],
    kind: LinkKind,
    name: &str,
) -> Result<(PathBuf, bool), String> {
    library_name(name)?;
    let suffix = match kind {
        LinkKind::Static => "a",
        LinkKind::Dynamic if target.os == "macos" => "dylib",
        LinkKind::Dynamic if target.os == "windows" => "dll.a",
        LinkKind::Dynamic => "so",
    };
    let file = format!("lib{name}.{suffix}");
    for dir in dirs {
        let candidate = dir.join(&file);
        if candidate.is_file() {
            // Absolute SDK directories often point into a versioned tree.
            // Keep relative package paths subject to the original boundary.
            return Ok((candidate, true));
        }
    }
    let output = cc(config)
        .arg(format!("-print-file-name={file}"))
        .output()
        .map_err(|e| e.to_string())?;
    let path = PathBuf::from(String::from_utf8_lossy(&output.stdout).trim());
    if output.status.success() && path.is_absolute() && path.is_file() {
        return Ok((path.canonicalize().map_err(|e| e.to_string())?, false));
    }
    Err(format!(
        "Cannot find {file} in libraryDirs or the C compiler search path"
    ))
}

/// Validate exact file requests before handing them to the driver. Unix
/// shared objects often carry a version suffix after .so. A Windows .lib
/// may be either an import library or a static archive.
fn check_kind(path: &Path, kind: LinkKind) -> Result<(), String> {
    let file = path.file_name().unwrap_or_default().to_string_lossy();
    let ok = match kind {
        LinkKind::Static => file.ends_with(".a") && !file.ends_with(".dll.a"),
        LinkKind::Dynamic => {
            file.ends_with(".so")
                || file.ends_with(".dylib")
                || file.ends_with(".tbd")
                || file.ends_with(".dll.a")
                || file.rsplit_once(".so.").is_some_and(|(_, v)| {
                    v.split('.')
                        .all(|s| !s.is_empty() && s.bytes().all(|b| b.is_ascii_digit()))
                })
        }
    };
    if ok || file.ends_with(".lib") {
        Ok(())
    } else {
        Err(format!("Expected a {kind:?} C library: {}", path.display()))
    }
}

impl ForeignInputs {
    /// Absolute file arguments prevent another package's -L flags from changing
    /// exact choices. Supply a run path for local SONAME and @rpath imports.
    fn library(
        &mut self,
        config: &BuildConfig,
        root: &Path,
        dependency: bool,
        dirs: &[PathBuf],
        library: &LinkLibrary,
    ) -> Result<(), String> {
        let (kind, file, local) = match library {
            LinkLibrary::Name(name) => {
                library_name(name)?;
                self.link.push(format!("-l{name}").into());
                return Ok(());
            }
            LinkLibrary::File { kind, path } => (
                *kind,
                resolve(root, path, Input::Library, dependency)?,
                true,
            ),
            LinkLibrary::Search { kind, name } => {
                let (file, local) = search(config, self.target, dirs, *kind, name)?;
                let file = if local {
                    let dir = file.parent().unwrap();
                    let external = !dependency && !dir.starts_with(root);
                    let canonical = file.canonicalize().map_err(|e| e.to_string())?;
                    let base = if dependency {
                        root.join("src")
                    } else {
                        root.to_owned()
                    };
                    if !external && !canonical.starts_with(base) {
                        return Err(format!("C library leaves its package: {}", file.display()));
                    }
                    canonical
                } else {
                    file
                };
                (*kind, file, local)
            }
        };
        check_kind(&file, kind)?;
        if local
            && kind == LinkKind::Dynamic
            && self.target.os != "windows"
            && file.extension().is_none_or(|ext| ext != "tbd")
        {
            let dir = file.parent().unwrap();
            if self.run_paths.insert(dir.to_owned()) {
                self.link.extend([
                    "-Xlinker".into(),
                    "-rpath".into(),
                    "-Xlinker".into(),
                    dir.as_os_str().into(),
                ]);
            }
        }
        self.link.push(file.into_os_string());
        Ok(())
    }
}

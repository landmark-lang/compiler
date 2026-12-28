//! Compile each package's declared C sources independently. Always rebuild
//! these inputs, including header probes, so changes to transitive headers
//! cannot be hidden by the runtime or generated-object caches.
use super::{cc, run, BuildConfig, Path, PathBuf};
use crate::{config::CInputs, ffi::Bridge};
use std::{ffi::OsString, fs, path::Component};

/// Only these object paths and linker arguments enter the final artifact.
#[derive(Default)]
pub struct ForeignInputs {
    pub(super) objects: Vec<PathBuf>,
    pub(super) link: Vec<OsString>,
}

/// Reject absolute paths, traversal and symlinks leaving the package. The
/// package mirror and lock cover only files below src in installed libraries.
fn resolve(root: &Path, path: &str, directory: bool, dependency: bool) -> Result<PathBuf, String> {
    let input = Path::new(path);
    if path.is_empty()
        || !input
            .components()
            .all(|c| matches!(c, Component::Normal(_) | Component::CurDir))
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
    if !full.starts_with(base)
        || (if directory {
            !full.is_dir()
        } else {
            !full.is_file() || full.extension().is_none_or(|s| s != "c")
        })
    {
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
        main: &CInputs,
        dependencies: &[(String, CInputs)],
        bridges: &[Bridge],
    ) -> Result<Self, String> {
        let mut result = Self::default();
        let mut pending = bridges
            .iter()
            .map(|b| {
                let path = Path::new(&b.source)
                    .canonicalize()
                    .map_err(|e| format!("{}: {e}", b.source))?;
                Ok((path, b))
            })
            .collect::<Result<Vec<_>, String>>()?;
        let packages = std::iter::once((&config.working_directory, main))
            .chain(dependencies.iter().map(|(root, c)| (root, c)));
        for (index, (root, inputs)) in packages.enumerate() {
            let root = Path::new(root).canonicalize().map_err(|e| e.to_string())?;
            let mut includes = Vec::new();
            for path in &inputs.include_dirs {
                includes.push(resolve(&root, path, true, index != 0)?);
            }
            let mut units = vec![];
            for path in &inputs.sources {
                let file = resolve(&root, path, false, index != 0)?;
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
                if source.starts_with(root.join("src"))
                    || (index == 0
                        && source.starts_with(
                            Path::new(&config.paths.std)
                                .canonicalize()
                                .map_err(|e| e.to_string())?,
                        ))
                {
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
            for path in &inputs.library_dirs {
                result.link.push("-L".into());
                result
                    .link
                    .push(resolve(&root, path, true, index != 0)?.into_os_string());
            }
            for library in &inputs.libraries {
                if !library.starts_with(|c: char| c.is_ascii_alphanumeric() || c == '_')
                    || !library
                        .bytes()
                        .all(|b| b.is_ascii_alphanumeric() || b"_.+-".contains(&b))
                {
                    return Err(format!("Invalid C library name: {library}"));
                }
                result.link.push(format!("-l{library}").into());
            }
        }
        if let Some((source, _)) = pending.first() {
            return Err(format!("No package owns C binding in {}", source.display()));
        }
        Ok(result)
    }
}

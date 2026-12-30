//! Package compilation and host linking.
mod freestanding;
mod testing;
use crate::{
    ast::AstArena,
    config::{BuildConfig, Diagnostic, DiagnosticDomain, PackageManifest},
};
use std::{env, fs, path::Path};
pub use testing::{is_test_source, run as test_package};

/// Input entry point and output locations for one package and profile.
#[derive(Debug, Clone)]
struct BuildPlan {
    main_file: String,
    output_dir: String,
    dist_dir: String,
    executable: String,
}

fn build_error(code: &'static str, message: impl Into<String>) -> Vec<Diagnostic> {
    vec![Diagnostic::error(
        code,
        DiagnosticDomain::Build,
        message,
        None,
    )]
}

/// Select the application or library entry and its install or local output.
fn build_plan(config: &BuildConfig, manifest: &PackageManifest, install: bool) -> BuildPlan {
    let main_file = if manifest.r#type == "app" {
        format!("{}/src/main.lmk", config.working_directory)
    } else if Path::new(&config.working_directory)
        .join("src/lib.lmk")
        .exists()
    {
        format!("{}/src/lib.lmk", config.working_directory)
    } else {
        format!("{}/src/test.lmk", config.working_directory)
    };

    let output_dir = if install {
        format!("{}/bin", config.paths.root)
    } else if config.debug_mode {
        format!("{}/build/debug", config.working_directory)
    } else {
        format!("{}/build/release", config.working_directory)
    };

    let dist_dir = format!("{}/dist", config.working_directory);
    let executable = if manifest.r#type == "app" {
        format!("{}/{}", output_dir, manifest.name)
    } else {
        format!("{}/lib{}.a", output_dir, manifest.name)
    };

    BuildPlan {
        main_file,
        output_dir,
        dist_dir,
        executable,
    }
}

fn ensure_output_dir(output_dir: &str) -> Result<(), Vec<Diagnostic>> {
    std::fs::create_dir_all(output_dir).map_err(|error| {
        build_error(
            "BUILD-002",
            format!("Cannot create output directory '{}': {}", output_dir, error),
        )
    })
}

fn print_build_banner(config: &BuildConfig, manifest: &PackageManifest) {
    if manifest.private {
        eprintln!(
            "🔒 \x1b[3mBuilding '{}' as a private package.\x1b[0m",
            manifest.pretty_name
        );
    }

    if config.debug_mode {
        eprintln!(
            "🪳 \x1b[3mBuilding version {} of '{}' in debug mode.\x1b[0m",
            manifest.version, manifest.name
        );
    } else {
        eprintln!(
            "🎬 \x1b[3mBuilding version {} of '{}' in release mode.\x1b[0m",
            manifest.version, manifest.name
        );
    }
}

// ── Target triple ─────────────────────────────────────────────────────────────

/// Build a clang/zig target triple for the host platform.  Mirrors
/// `buildClangTarget()` in `build.go`.
pub fn build_target_triple() -> String {
    let arch = match env::consts::ARCH {
        "x86_64" => "x86_64",
        "aarch64" | "arm64" => "arm64",
        "arm" => "arm",
        other => other,
    };
    let os = match env::consts::OS {
        "linux" => "-linux-musl",
        "windows" => "-windows",
        "macos" => "-darwin",
        other => other,
    };
    format!("{}{}", arch, os)
}

pub struct ProgressBar {
    pub total: usize,
    pub current: usize,
}

impl ProgressBar {
    pub fn new(total: usize) -> Self {
        Self { total, current: 0 }
    }

    /// Print the progress bar, mirroring `updateProgressBar` in `build.go`.
    pub fn tick(&mut self) {
        const BARS: usize = 50;
        if self.current < self.total {
            self.current += 1;
        }

        let filled = if self.total > 0 {
            self.current * BARS / self.total
        } else {
            BARS
        };
        let empty = BARS.saturating_sub(filled);

        let color = if self.current == 0 {
            "\x1b[37m"
        } else {
            "\x1b[32m"
        };
        let reset = "\x1b[0m";

        eprint!("\r🏗️  {}", color);
        for _ in 0..filled {
            eprint!("▇");
        }
        eprint!("\x1b[37m");
        for _ in 0..empty {
            eprint!("▇");
        }
        eprint!(
            "  {} of {} objects built {}",
            self.current, self.total, reset
        );

        if self.current == self.total {
            eprintln!();
        }
    }
}

/// Parse a complete graph, emit the package header and body, then invoke
/// the host toolchain. Persist checksums only after the native artifact and
/// any public library header are available.
///
/// # Errors
///
/// Return frontend diagnostics or the failing native build stage. An older
/// artifact on disk is insufficient evidence that the current build worked.
pub fn build_package(
    config: &BuildConfig,
    manifest: &PackageManifest,
    install: bool,
) -> Result<(), Vec<Diagnostic>> {
    if config.freestanding {
        if install || config.sanitize || manifest.r#type != "app" {
            return Err(build_error(
                "TARGET",
                "Freestanding requires an application build without install or hosted sanitizers",
            ));
        }
        return compile(
            config,
            manifest,
            &freestanding::plan(config, manifest),
            false,
        );
    }
    compile(
        config,
        manifest,
        &build_plan(config, manifest, install),
        false,
    )
}

/// Compile a selected entry point using the ordinary ABI, dependency
/// verification and C adapter checks for both tests and production.
fn compile(
    config: &BuildConfig,
    manifest: &PackageManifest,
    plan: &BuildPlan,
    testing: bool,
) -> Result<(), Vec<Diagnostic>> {
    manifest
        .validate()
        .map_err(|e| build_error("MANIFEST", e))?;
    config
        .paths
        .check_abi()
        .map_err(|e| build_error("SDK", e))?;
    crate::packages::verify(
        Path::new(&config.working_directory),
        Path::new(&config.paths.lib),
        manifest,
    )
    .map_err(|e| build_error("DEPENDENCY", e))?;
    ensure_output_dir(&plan.output_dir)?;
    ensure_output_dir(&plan.dist_dir)?;
    // Both profiles emit into dist. Keep concurrent invocations from
    // linking one invocation's header against the other one's source.
    let lock = fs::OpenOptions::new()
        .create(true)
        .truncate(false)
        .write(true)
        .open(Path::new(&plan.dist_dir).join(".build.lock"))
        .map_err(|e| build_error("LOCK", e.to_string()))?;
    lock.lock()
        .map_err(|e| build_error("LOCK", e.to_string()))?;
    print_build_banner(config, manifest);
    let mut arena = AstArena::new();
    let mut parser = crate::parser::Parser::new_with_paths(
        &config.working_directory,
        manifest.clone(),
        config.paths.clone(),
    );
    // Source hashes alone cannot reconstruct declarations or their dependencies.
    parser.full_graph = true;
    if testing || config.freestanding {
        // Keep the target-specific graph out of the regular package checksum tree.
        parser.use_sources(|path| fs::read_to_string(path).map_err(|e| format!("{path}: {e}")));
    }
    let app = manifest.r#type == "app";
    let ns = format!("{}::{}", manifest.name, if app { "main" } else { "lib" });
    let root = parser
        .parse_file(&mut arena, &plan.main_file, true, &ns)
        .map_err(|e| vec![e.diagnostic])?;
    if testing && !parser.diagnostics.iter().any(|d| d.is_error()) {
        parser
            .test_harness(&mut arena, root)
            .map_err(|e| build_error("TEST", e))?;
    }
    if parser.diagnostics.iter().any(|d| d.is_error()) {
        return Err(parser
            .diagnostics
            .into_iter()
            .filter(|d| d.is_error())
            .collect());
    }
    if config.freestanding
        && (!manifest.c.is_empty() || parser.c_packages.iter().any(|(_, c)| !c.is_empty()))
    {
        return Err(build_error(
            "TARGET",
            "Freestanding does not link package C inputs",
        ));
    }
    let target = if config.freestanding {
        crate::config::Target::LINUX_ARM64
    } else {
        manifest.target
    };
    let program = crate::emitter::emit_target(
        &mut arena,
        &parser.namespaces,
        root,
        app,
        config.level(),
        target,
    )
    .map_err(crate::config::diagnostic::lowering_errors)?;
    let path = Path::new(&plan.dist_dir);
    let src = path.join(format!("{}.lmk.c", manifest.name));
    let header = format!("{}.lmk.h", manifest.name);
    fs::write(path.join(&header), program.header)
        .and_then(|_| fs::write(&src, format!("#include \"{header}\"\n{}", program.body)))
        .map_err(|e| build_error("BUILD-008", e.to_string()))?;
    if config.freestanding {
        freestanding::link(config, &src, &plan.executable).map_err(|e| build_error("TARGET", e))?;
        eprintln!("Built static aarch64-linux image -> {}", plan.executable);
        return Ok(());
    }
    let work = if testing {
        Path::new(&plan.output_dir).join("native")
    } else {
        Path::new(&config.working_directory).join(if config.debug_mode {
            "build/debug/native"
        } else {
            "build/release/native"
        })
    };
    fs::create_dir_all(&work).map_err(|e| build_error("NATIVE", e.to_string()))?;
    let inputs = crate::runtime::ForeignInputs::compile(
        config,
        &work,
        manifest,
        &parser.c_packages,
        &program.bridges,
    )
    .map_err(|e| build_error("FFI", e))?;
    crate::runtime::assemble(
        config,
        &work,
        &src,
        Path::new(&plan.executable),
        app,
        program.modules,
        inputs,
    )
    .map_err(|e| build_error("NATIVE", e))?;
    if !app {
        fs::copy(
            path.join(&header),
            Path::new(&plan.output_dir).join(&header),
        )
        .map_err(|e| build_error("HEADER", e.to_string()))?;
    }
    parser
        .write_checksums()
        .map_err(|e| build_error("CACHE", e))?;
    eprintln!(
        "Built {} namespaces -> {}",
        parser.namespaces.len(),
        plan.executable
    );
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::config::CompilerPaths;

    #[test]
    fn target_triple_not_empty() {
        let triple = build_target_triple();
        assert!(!triple.is_empty());
    }

    #[test]
    fn progress_bar_smoke() {
        let mut bar = ProgressBar::new(3);
        for _ in 0..3 {
            bar.tick(); // should not panic
        }
        assert_eq!(bar.current, 3);
        bar.tick();
        assert_eq!(bar.current, 3, "progress should not exceed total");
    }

    #[test]
    fn build_plan_uses_main_file_and_debug_output_for_apps() {
        let mut config = BuildConfig::new("/workspace/demo", CompilerPaths::from_root("/compiler"));
        config.debug_mode = true;

        let manifest = PackageManifest {
            name: "demo".into(),
            r#type: "app".into(),
            ..PackageManifest::default()
        };

        let plan = build_plan(&config, &manifest, false);
        assert_eq!(plan.main_file, "/workspace/demo/src/main.lmk");
        assert_eq!(plan.output_dir, "/workspace/demo/build/debug");
        assert_eq!(plan.executable, "/workspace/demo/build/debug/demo");
    }

    #[test]
    fn build_plan_uses_install_output_and_test_entry_for_non_apps() {
        let config = BuildConfig::new("/workspace/lib", CompilerPaths::from_root("/compiler"));
        let manifest = PackageManifest {
            name: "libdemo".into(),
            r#type: "library".into(),
            ..PackageManifest::default()
        };

        let plan = build_plan(&config, &manifest, true);
        assert_eq!(plan.main_file, "/workspace/lib/src/test.lmk");
        assert_eq!(plan.output_dir, "/compiler/bin");
        assert_eq!(plan.executable, "/compiler/bin/liblibdemo.a");
    }

    #[test]
    fn host_flags_include_selected_optimization() {
        let mut config = BuildConfig::new("test", CompilerPaths::from_root("sdk"));
        for level in 0..=3 {
            config.optimization = Some(level);
            assert!(crate::runtime::cc(&config)
                .get_args()
                .any(|s| s == format!("-O{level}").as_str()));
        }
    }
}

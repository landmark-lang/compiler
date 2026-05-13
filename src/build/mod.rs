/// Build orchestration — mirrors `compiler/build.go`.
///
/// Responsibilities:
/// - Derive the target triple for the zig cc / clang backend.
/// - Drive the parser across all source files.
/// - Print the progress bar.
/// - Invoke the backend assembler.
use std::env;
use std::process::ExitStatus;
use std::time::{SystemTime, UNIX_EPOCH};

use crate::config::{BuildConfig, Diagnostic, DiagnosticDomain, PackageManifest};

#[derive(Debug, Clone)]
struct BuildPlan {
    main_file: String,
    output_dir: String,
    executable: String,
    zig: String,
}

#[derive(Debug, Clone)]
struct ParseSummary {
    errors: Vec<Diagnostic>,
    total_namespaces: usize,
    skipped_files: usize,
    checksum_error: Option<Diagnostic>,
}

fn now_millis() -> u128 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default()
        .as_millis()
}

fn build_error(code: &'static str, message: impl Into<String>) -> Vec<Diagnostic> {
    vec![Diagnostic::error(
        code,
        DiagnosticDomain::Build,
        message,
        None,
    )]
}

fn build_plan(config: &BuildConfig, manifest: &PackageManifest, install: bool) -> BuildPlan {
    let main_file = if manifest.r#type == "app" {
        format!("{}/src/main.lmk", config.working_directory)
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

    let executable = format!("{}/{}", output_dir, manifest.name);
    let zig = format!("{}/zig", config.paths.util);

    BuildPlan {
        main_file,
        output_dir,
        executable,
        zig,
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

fn run_parser(config: &BuildConfig, manifest: &PackageManifest, main_file: &str) -> ParseSummary {
    let mut arena = crate::ast::AstArena::new();
    let mut parser = crate::parser::Parser::new_with_paths(
        &config.working_directory,
        manifest.clone(),
        config.paths.clone(),
    );
    let namespace_id = format!("{}::main", manifest.name);
    let _ = parser.parse_file(&mut arena, main_file, true, &namespace_id);
    let checksum_error = parser
        .write_checksums()
        .err()
        .map(|error| Diagnostic::error("BUILD-STEP-002", DiagnosticDomain::Build, error, None));

    let errors = parser
        .diagnostics
        .iter()
        .filter(|diagnostic| diagnostic.is_error())
        .cloned()
        .collect();

    ParseSummary {
        errors,
        total_namespaces: parser.namespaces.len(),
        skipped_files: parser.skipped_files,
        checksum_error,
    }
}

fn print_skip_summary(summary: &ParseSummary) {
    if summary.skipped_files > 0 {
        eprintln!(
            "✅ \x1b[32;3mSkipped {} unchanged files (Building {} files)\x1b[0m",
            summary.skipped_files,
            summary.total_namespaces,
        );
    }
}

fn print_no_files_message(manifest: &PackageManifest) {
    eprintln!(
        "✅ \x1b[32;3mNo files needed to be built for {}\x1b[0m",
        manifest.pretty_name
    );
}

fn render_progress(total_namespaces: usize) {
    if total_namespaces == 0 {
        return;
    }

    let mut bar = ProgressBar::new(total_namespaces);
    for _ in 0..total_namespaces {
        bar.tick();
    }
}

fn build_assembler_args(config: &BuildConfig, executable: &str) -> Vec<String> {
    let triple = build_target_triple();
    let rt_include = format!("-I{}/lmk_rt/include", config.paths.util);
    let rt_lib = format!("-L{}/lmk_rt", config.paths.util);
    let rt_link = format!("-lrt_lmk.{}", triple);

    let mut args = vec!["cc".into()];
    if config.debug_mode {
        args.push("-DNDEBUG".into());
        args.push("-D_GLIBCXX_DEBUG".into());
    } else {
        args.push("-O3".into());
    }

    args.extend([
        "-w".into(),
        "-o".into(),
        executable.to_owned(),
        rt_include,
        rt_lib,
        format!("--target={}", triple),
        rt_link,
    ]);

    args
}

fn run_assembler(
    zig: &str,
    args: &[String],
    working_dir: &str,
) -> Result<ExitStatus, Vec<Diagnostic>> {
    let mut process = std::process::Command::new(zig)
        .args(args)
        .current_dir(working_dir)
        .spawn()
        .map_err(|error| {
            build_error(
                "BUILD-003",
                format!("Failed to start assembler '{}': {}", zig, error),
            )
        })?;

    process
        .wait()
        .map_err(|error| build_error("BUILD-004", format!("Assembler process error: {}", error)))
}

fn print_build_result(
    manifest: &PackageManifest,
    summary: &ParseSummary,
    time_start: u128,
    status: ExitStatus,
) {
    let time_end = now_millis();

    if !status.success() {
        eprintln!(
            "\x1b[33m📢🚨 Assembler failed with exit code {:?}. \
             Please file a bug and attach the output above.\x1b[0m",
            status.code()
        );
        return;
    }

    eprintln!(
        "✅ \x1b[32;3mBuilt {}/{} files from '{}' successfully\x1b[0m (in {:.3}s)",
        summary
            .total_namespaces
            .saturating_sub(summary.skipped_files),
        summary.total_namespaces,
        manifest.pretty_name,
        (time_end - time_start) as f64 / 1000.0,
    );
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

/// Top-level build driver.  Mirrors `BuildPackage` in `build.go`.
pub fn build_package(
    config: &BuildConfig,
    manifest: &PackageManifest,
    install: bool,
) -> Result<(), Vec<Diagnostic>> {
    let time_start = now_millis();
    let plan = build_plan(config, manifest, install);

    ensure_output_dir(&plan.output_dir)?;
    print_build_banner(config, manifest);

    let summary = run_parser(config, manifest, &plan.main_file);
    print_skip_summary(&summary);
    if summary.total_namespaces > 0 {
        render_progress(summary.total_namespaces);
    } else {
        print_no_files_message(manifest);
    }

    if let Some(error) = summary.checksum_error.clone() {
        return Err(vec![error]);
    }

    if !summary.errors.is_empty() {
        return Err(summary.errors);
    }

    let args = build_assembler_args(config, &plan.executable);
    let status = run_assembler(&plan.zig, &args, &config.paths.util)?;
    print_build_result(manifest, &summary, time_start, status);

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
        assert_eq!(plan.zig, "/compiler/util/zig");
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
        assert_eq!(plan.executable, "/compiler/bin/libdemo");
    }

    #[test]
    fn assembler_args_include_target_and_output() {
        let mut config = BuildConfig::new("/workspace/demo", CompilerPaths::from_root("/compiler"));
        config.debug_mode = false;

        let args = build_assembler_args(&config, "/workspace/demo/build/release/demo");
        assert_eq!(args.first().map(String::as_str), Some("cc"));
        assert!(args.iter().any(|arg| arg == "-O3"));
        assert!(args.iter().any(|arg| arg == "-o"));
        assert!(args
            .iter()
            .any(|arg| arg == "/workspace/demo/build/release/demo"));
        assert!(args.iter().any(|arg| arg.starts_with("--target=")));
    }
}

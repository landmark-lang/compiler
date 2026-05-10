/// Build orchestration — mirrors `compiler/build.go`.
///
/// Responsibilities:
/// - Derive the target triple for the zig cc / clang backend.
/// - Drive the parser across all source files.
/// - Print the progress bar.
/// - Invoke the backend assembler.
use std::env;
use std::time::{SystemTime, UNIX_EPOCH};

use crate::config::{BuildConfig, Diagnostic, DiagnosticDomain, PackageManifest};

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

// ── Progress bar ──────────────────────────────────────────────────────────────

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
        let filled = if self.total > 0 {
            self.current * BARS / self.total
        } else {
            BARS
        };
        let empty = BARS.saturating_sub(filled);

        let color = if self.current == 0 { "\x1b[37m" } else { "\x1b[32m" };
        let reset = "\x1b[0m";

        eprint!("\r🏗️  {}", color);
        for _ in 0..filled {
            eprint!("▇");
        }
        eprint!("\x1b[37m");
        for _ in 0..empty {
            eprint!("▇");
        }
        eprint!("  {} of {} objects built{}", self.current, self.total, reset);

        if self.current == self.total {
            eprintln!();
        } else {
            self.current += 1;
        }
    }
}

// ── Build session ─────────────────────────────────────────────────────────────

/// Top-level build driver.  Mirrors `BuildPackage` in `build.go`.
pub fn build_package(
    config: &BuildConfig,
    manifest: &PackageManifest,
    install: bool,
) -> Result<(), Vec<Diagnostic>> {
    let time_start = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default()
        .as_millis();

    // Determine the entry-point file.
    let main_file = if manifest.r#type == "app" {
        format!("{}/src/main.lmk", config.working_directory)
    } else {
        format!("{}/src/test.lmk", config.working_directory)
    };

    // Determine the output directory.
    let output_dir = if install {
        format!("{}/bin", config.paths.root)
    } else if config.debug_mode {
        format!("{}/build/debug", config.working_directory)
    } else {
        format!("{}/build/release", config.working_directory)
    };

    if let Err(e) = std::fs::create_dir_all(&output_dir) {
        return Err(vec![Diagnostic::error(
            "BUILD-002",
            DiagnosticDomain::Build,
            format!("Cannot create output directory '{}': {}", output_dir, e),
            None,
        )]);
    }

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

    // Run the parser.
    let mut arena = crate::ast::AstArena::new();
    let mut parser = crate::parser::Parser::new(&config.working_directory, manifest.clone());
    let namespace_id = format!(
        "{}::main",
        manifest.name
    );
    let _ = parser.parse_file(&mut arena, &main_file, true, &namespace_id);

    // Surface parse diagnostics.
    let errors: Vec<Diagnostic> = parser
        .diagnostics
        .iter()
        .filter(|d| d.is_error())
        .cloned()
        .collect();

    let total_namespaces = parser.namespaces.len();
    let skipped = parser.skipped_files;

    if skipped > 0 {
        eprintln!(
            "✅ \x1b[32;3mSkipped {} unchanged files (building {} files)\x1b[0m",
            skipped,
            total_namespaces.saturating_sub(skipped)
        );
    }

    // Progress bar.
    let mut bar = ProgressBar::new(total_namespaces.max(1));
    for _ in 0..total_namespaces {
        bar.tick();
    }

    if !errors.is_empty() {
        return Err(errors);
    }

    // Assemble the zig cc command-line.
    let zig = format!("{}/zig", config.paths.util);
    let triple = build_target_triple();
    let executable = format!("{}/{}", output_dir, manifest.name);
    let rt_include = format!("-I{}/lmk_rt/include", config.paths.util);
    let rt_lib = format!("-L{}/lmk_rt", config.paths.util);
    let rt_link = format!("-lrt_lmk.{}", triple);

    let mut args: Vec<String> = vec!["cc".into()];
    if config.debug_mode {
        args.push("-DNDEBUG".into());
        args.push("-D_GLIBCXX_DEBUG".into());
    } else {
        args.push("-O3".into());
    }
    args.extend([
        "-w".into(),
        "-o".into(),
        executable.clone(),
        rt_include,
        rt_lib,
        format!("--target={}", triple),
        rt_link,
    ]);

    let mut zig_proc = match std::process::Command::new(&zig)
        .args(&args)
        .current_dir(&config.paths.util)
        .spawn()
    {
        Ok(p) => p,
        Err(e) => {
            return Err(vec![Diagnostic::error(
                "BUILD-003",
                DiagnosticDomain::Build,
                format!("Failed to start assembler '{}': {}", zig, e),
                None,
            )]);
        }
    };

    let status = match zig_proc.wait() {
        Ok(s) => s,
        Err(e) => {
            return Err(vec![Diagnostic::error(
                "BUILD-004",
                DiagnosticDomain::Build,
                format!("Assembler process error: {}", e),
                None,
            )]);
        }
    };

    let time_end = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default()
        .as_millis();

    if !status.success() {
        eprintln!(
            "\x1b[33m📢🚨 Assembler failed with exit code {:?}. \
             Please file a bug and attach the output above.\x1b[0m",
            status.code()
        );
    } else {
        eprintln!(
            "✅ \x1b[32;3mBuilt {}/{} files from '{}' successfully\x1b[0m (in {:.3}s)",
            total_namespaces.saturating_sub(skipped),
            total_namespaces,
            manifest.name,
            (time_end - time_start) as f64 / 1000.0,
        );
    }

    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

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
    }
}

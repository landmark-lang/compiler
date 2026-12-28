//! Link the first standalone target. Linux loads a static ELF image, supplies
//! a zeroed BSS and aligned entry stack, and implements the exit syscall.
//! Zig supplies Clang and LLD for cross compilation without a target sysroot.
use super::*;
use std::process::Command;

/// Keep target artifacts and generated headers out of the hosted build cache.
pub(super) fn plan(config: &BuildConfig, manifest: &PackageManifest) -> BuildPlan {
    let mut plan = build_plan(config, manifest, false);
    let profile = if config.debug_mode {
        "debug"
    } else {
        "release"
    };
    let dir = format!(
        "{}/build/freestanding/aarch64-linux/{profile}",
        config.working_directory
    );
    plan.executable = format!("{dir}/{}", manifest.name);
    plan.dist_dir = format!("{dir}/generated");
    plan.output_dir = dir;
    plan
}

/// No startup objects, platform headers, sanitizer runtime or implicit C
/// libraries. Missing compiler helpers are link errors even at level zero.
pub(super) fn link(config: &BuildConfig, src: &Path, output: &str) -> Result<(), String> {
    let child = Command::new("zig")
        .args([
            "cc",
            "-target",
            "aarch64-freestanding-none",
            "-std=gnu18",
            "-ffreestanding",
            "-fno-builtin",
            "-fno-stack-protector",
            "-fno-sanitize=all",
            "-nostdlib",
            "-static",
            "-Wl,-e,_start",
            "-Werror=implicit-function-declaration",
        ])
        .arg(format!("-O{}", config.level()))
        .arg(src)
        .arg("-o")
        .arg(output)
        .output()
        .map_err(|e| format!("Freestanding builds require zig cc on PATH: {e}"))?;
    if !child.status.success() {
        return Err(format!(
            "Freestanding link failed: {}",
            String::from_utf8_lossy(&child.stderr)
        ));
    }
    Ok(())
}

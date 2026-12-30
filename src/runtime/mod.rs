//! Build the same static runtime as Meson, using the application's toolchain
//! and instrumentation. Keep source, object and archive paths separate.
mod foreign;
use crate::config::BuildConfig;
pub use foreign::ForeignInputs;
use sha2::{Digest, Sha256};
use std::{
    fs,
    path::{Path, PathBuf},
    process::Command,
};

/// Run a native tool and include its exit status and stderr in build failures.
pub fn run(cmd: &mut Command) -> Result<(), String> {
    let output = cmd.output().map_err(|e| format!("{cmd:?}: {e}"))?;
    if output.status.success() {
        Ok(())
    } else {
        Err(format!(
            "{cmd:?} exited with {}\n{}",
            output.status,
            String::from_utf8_lossy(&output.stderr)
        ))
    }
}

/// Construct the shared compiler command for package and runtime sources.
pub fn cc(config: &BuildConfig) -> Command {
    let mut cmd = Command::new(std::env::var_os("CC").unwrap_or_else(|| "cc".into()));
    cmd.args([
        "-std=gnu17",
        "-pthread",
        "-Werror=implicit-function-declaration",
        "-Werror=incompatible-pointer-types",
    ])
    .arg(format!("-O{}", config.level()))
    .arg(format!("-I{}/runtime/include", config.paths.root));
    // Keep the scalar override in the command fingerprint. Switching backends
    // in the same output directory must also rebuild the runtime archive.
    if std::env::var_os("LMK_NO_SIMD").is_some_and(|value| value == "1") {
        cmd.arg("-DLMK_NO_SIMD=1");
    }
    // Native continuations share the OS thread's signal mask. Integrations
    // requiring per-task masks can select the system implementation for
    // both the package and its runtime, including the archive cache key.
    if std::env::var_os("LMK_USE_UCONTEXT").is_some_and(|value| value == "1") {
        cmd.arg("-DLMK_USE_UCONTEXT=1");
    }
    if config.debug_mode || config.sanitize {
        cmd.arg("-g");
    }
    if config.sanitize {
        cmd.args([
            "-fsanitize=address,undefined",
            "-fno-sanitize-recover=all",
            "-fno-omit-frame-pointer",
        ]);
    }
    cmd
}
/// Include headers in the archive fingerprint even though only C files produce objects.
fn collect(dir: &Path, files: &mut Vec<PathBuf>) -> std::io::Result<()> {
    for entry in fs::read_dir(dir)? {
        let path = entry?.path();
        if path.is_dir() {
            collect(&path, files)?;
        } else if matches!(path.extension().and_then(|e| e.to_str()), Some("c" | "h")) {
            files.push(path);
        }
    }
    Ok(())
}

fn fingerprint(hash: Sha256) -> String {
    hash.finalize().iter().map(|b| format!("{b:02x}")).collect()
}

/// Include the artifact itself in each stamp. An interrupted build or
/// external modification cannot turn a stale object into a cache hit.
fn stamp(key: &str, path: &Path) -> Result<String, String> {
    let bytes = fs::read(path).map_err(|e| e.to_string())?;
    Ok(format!(
        "{key} {}",
        fingerprint(Sha256::new().chain_update(bytes))
    ))
}

fn reusable(key: &str, path: &Path, record: &Path) -> bool {
    matches!((fs::read_to_string(record),stamp(key,path)),(Ok(saved),Ok(actual)) if saved==actual)
}

fn hash_file(hash: &mut Sha256, path: &Path) -> Result<(), String> {
    let bytes = fs::read(path).map_err(|e| format!("{}: {e}", path.display()))?;
    for data in [path.as_os_str().as_encoded_bytes(), bytes.as_slice()] {
        hash.update((data.len() as u64).to_le_bytes());
        hash.update(data);
    }
    Ok(())
}

/// Decide from resolved native calls, never from text in comments or
/// string literals. Ordinary packages need neither OpenSSL nor libxml2.
#[derive(Default, Clone, Copy)]
pub struct NativeModules {
    pub markup: bool,
    /// An emitted function calls the memory-only OpenSSL adapter.
    pub tls: bool,
    /// Shared message codecs and optional HTTP/2 session provider.
    pub http: bool,
    pub http2: bool,
}

/// Build the package object and its matching runtime archive.
///
/// Hash the tool invocation, architecture, source files and headers before
/// reusing the archive. Keep runtime objects separate from library exports.
/// The final application supplies libuv and links a single runtime.
///
/// # Errors
///
/// A failed compile, archive or link aborts the build before source hashes
/// can be committed by the package driver.
pub fn assemble(
    config: &BuildConfig,
    dir: &Path,
    source: &Path,
    output: &Path,
    app: bool,
    modules: NativeModules,
    foreign: ForeignInputs,
) -> Result<(), String> {
    // A CC wrapper may change ABI without changing its --version output.
    // Use the selected ABI for provider paths and both object cache keys.
    let target = foreign.target;
    let rt = Path::new(&config.paths.root).join("runtime");
    let obj = dir.join("package.o");
    let mut files = vec![];
    // A static library only consumes SDK headers. The final application
    // supplies the runtime, including its platform providers.
    for sub in ["include"].into_iter().chain(app.then_some("src")) {
        collect(&rt.join(sub), &mut files)
            .map_err(|e| format!("Runtime at {}: {e}", rt.display()))?;
    }
    files.retain(|file| match file.file_name().and_then(|v| v.to_str()) {
        Some("markup.c") => modules.markup,
        Some("http.c") => modules.http || modules.http2,
        Some("http2.c") => modules.http2,
        Some("tls.c") => modules.tls,
        _ => true,
    });
    files.sort();
    // Apple SDKs do not ship OpenSSL. Prefer an explicit installation,
    // then the standard Homebrew prefixes. Other hosts can use system paths.
    let openssl = if app && modules.tls {
        let root = std::env::var_os("LMK_OPENSSL")
            .map(PathBuf::from)
            .or_else(|| {
                if target.os == "macos" {
                    let prefix = if target.arch == "aarch64" {
                        "/opt/homebrew"
                    } else {
                        "/usr/local"
                    };
                    Some(Path::new(prefix).join("opt/openssl@3"))
                } else {
                    None
                }
            });
        if let Some(dir) = &root {
            if !dir.is_absolute() || !dir.join("include/openssl/ssl.h").is_file() {
                return Err(
                    "TLS requires OpenSSL 3. Set LMK_OPENSSL to its absolute installation prefix"
                        .into(),
                );
            }
        }
        root
    } else {
        None
    };
    // HTTP/1 programs continue to build without the HTTP/2 provider.
    // Use the system search path on Unix or a relocatable installation prefix.
    let nghttp2 = if app && modules.http2 {
        let root = std::env::var_os("LMK_NGHTTP2")
            .map(PathBuf::from)
            .or_else(|| {
                (target.os == "macos").then(|| {
                    let prefix = if target.arch == "aarch64" {
                        "/opt/homebrew"
                    } else {
                        "/usr/local"
                    };
                    Path::new(prefix).join("opt/libnghttp2")
                })
            });
        if let Some(dir) = &root {
            if !dir.is_absolute() || !dir.join("include/nghttp2/nghttp2.h").is_file() {
                return Err("HTTP/2 requires libnghttp2 development files. Set LMK_NGHTTP2 to their absolute installation prefix".into());
            }
        }
        root
    } else {
        None
    };
    let mut xml_include = None;
    if app && modules.markup {
        let dir = if let Some(path) = std::env::var_os("LMK_XML_INCLUDE") {
            PathBuf::from(path)
        } else if target.os == "macos" {
            let sdk = Command::new("xcrun")
                .arg("--show-sdk-path")
                .output()
                .map_err(|e| format!("Locating libxml2 headers: {e}"))?;
            PathBuf::from(String::from_utf8_lossy(&sdk.stdout).trim()).join("usr/include/libxml2")
        } else {
            PathBuf::from("/usr/include/libxml2")
        };
        if !dir.join("libxml/parser.h").is_file() {
            return Err(
                "Markup requires libxml2 headers. Set LMK_XML_INCLUDE to their include directory"
                    .into(),
            );
        }
        xml_include = Some(dir);
    }
    let mut hash = Sha256::new();
    let version = Command::new(cc(config).get_program())
        .arg("--version")
        .output()
        .map_err(|e| e.to_string())?;
    if !version.status.success() {
        return Err("Cannot determine native compiler version".into());
    }
    hash.update(version.stdout);
    hash.update(format!("{xml_include:?}"));
    if let Some(dir) = &nghttp2 {
        hash_file(&mut hash, &dir.join("include/nghttp2/nghttp2.h"))?;
        hash_file(&mut hash, &dir.join("include/nghttp2/nghttp2ver.h"))?;
    }
    if let Some(dir) = &openssl {
        hash.update(format!("{dir:?}"));
        hash_file(&mut hash, &dir.join("include/openssl/opensslv.h"))?;
    }
    hash.update(format!("{:?} {target:?}", cc(config)));
    for name in [
        "SDKROOT",
        "CPATH",
        "C_INCLUDE_PATH",
        "MACOSX_DEPLOYMENT_TARGET",
        "DEVELOPER_DIR",
    ] {
        hash.update(format!("{name}={:?}", std::env::var_os(name)));
    }
    for f in files.iter().filter(|p| p.extension().unwrap() == "h") {
        hash_file(&mut hash, f)?;
    }
    let mut package_hash = hash.clone();
    for f in files.iter().filter(|p| p.extension().unwrap() == "c") {
        hash_file(&mut hash, f)?;
    }
    let key = fingerprint(hash);
    hash_file(&mut package_hash, source)?;
    hash_file(&mut package_hash, &source.with_extension("h"))?;
    let package_key = fingerprint(package_hash);
    let package_stamp = dir.join("package.sha256");
    if !reusable(&package_key, &obj, &package_stamp) {
        run(cc(config)
            .args(["-Wall", "-Werror=return-type", "-c"])
            .arg(source)
            .arg("-o")
            .arg(&obj))?;
        fs::write(&package_stamp, stamp(&package_key, &obj)?).map_err(|e| e.to_string())?;
    }
    if !app {
        // ar replaces named members but never prunes old inputs. Publish a
        // fresh archive so removing a C source cannot leave a stale symbol.
        let staged = output.with_extension("a.tmp");
        if staged.exists() {
            fs::remove_file(&staged).map_err(|e| e.to_string())?;
        }
        run(Command::new("ar")
            .arg("rcs")
            .arg(&staged)
            .arg(obj)
            .args(foreign.objects))?;
        return fs::rename(staged, output).map_err(|e| e.to_string());
    }
    let archive = dir.join("liblmk_rt.a");
    let runtime_stamp = dir.join("runtime.sha256");
    if !reusable(&key, &archive, &runtime_stamp) {
        let mut objects = vec![];
        for (i, file) in files
            .iter()
            .filter(|p| p.extension().unwrap() == "c")
            .enumerate()
        {
            let path = dir.join(format!("rt_{i}.o"));
            let mut cmd = cc(config);
            if let Some(dir) = &openssl {
                cmd.arg("-I").arg(dir.join("include"));
            }
            if let Some(dir) = &nghttp2 {
                cmd.arg("-I").arg(dir.join("include"));
            }
            if let Some(dir) = &xml_include {
                cmd.arg("-I").arg(dir);
            }
            run(cmd.arg("-c").arg(file).arg("-o").arg(&path))?;
            objects.push(path);
        }
        if archive.exists() {
            fs::remove_file(&archive).map_err(|e| e.to_string())?;
        }
        run(Command::new("ar").arg("rcs").arg(&archive).args(objects))?;
        fs::write(runtime_stamp, stamp(&key, &archive)?).map_err(|e| e.to_string())?;
    }
    let mut link = cc(config);
    link.arg(obj)
        .args(foreign.objects)
        .arg(archive)
        .args(foreign.link);
    let uv = rt.join("lib/libuv.a");
    if let Some(path) = std::env::var_os("LMK_LIBUV") {
        link.arg(path);
    } else if target.os == "macos" && target.arch == "aarch64" && uv.exists() {
        link.arg(uv);
    } else {
        link.arg("-luv");
    }
    if target.os == "linux" {
        link.args(["-ldl", "-lrt"]);
    }
    if modules.tls {
        if let Some(dir) = &openssl {
            let lib = if dir.join("lib64/libssl.so").is_file() {
                "lib64"
            } else {
                "lib"
            };
            link.arg("-L").arg(dir.join(lib));
        }
        link.args(["-lssl", "-lcrypto"]);
    }
    if modules.http2 {
        if let Some(dir) = &nghttp2 {
            let lib = if dir.join("lib64/libnghttp2.so").is_file() {
                "lib64"
            } else {
                "lib"
            };
            link.arg("-L").arg(dir.join(lib));
        }
        link.arg("-lnghttp2");
    }
    if modules.markup {
        link.arg("-lxml2");
    }
    run(link.arg("-lm").arg("-o").arg(output))
}

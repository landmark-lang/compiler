//! Run with LMK_HOME set or with compiler, runtime, std and lib as siblings.
//! cargo test --test native -- --ignored
use std::{
    fs,
    path::PathBuf,
    process::{Command, Output},
};

/// Use the same installation as the compiler under test. An SDK checkout
/// defaults to the compiler's parent when neither variable is set.
fn sdk_root() -> PathBuf {
    ["LMK_HOME", "LMK_ROOT"]
        .into_iter()
        .filter_map(std::env::var_os)
        .map(PathBuf::from)
        .find(|root| root.is_absolute())
        .unwrap_or_else(|| PathBuf::from(env!("CARGO_MANIFEST_DIR")).join(".."))
}

/// Cargo compiles ignored tests in a standalone frontend checkout. Only
/// load the SDK guide when a test actually runs its documented programs.
fn standard_library_guide() -> String {
    let path = sdk_root().join("std/README.md");
    fs::read_to_string(&path)
        .unwrap_or_else(|error| {
            panic!(
                "Cannot read {} ({error}). Set LMK_HOME to an SDK containing std/README.md",
                path.display()
            )
        })
        .replace("\r\n", "\n")
}

struct Project(PathBuf);
impl Project {
    fn new(label: &str) -> Self {
        let p = std::env::temp_dir().join(format!("landmark_{label}_{}", std::process::id()));
        fs::create_dir_all(p.join("src")).unwrap();
        fs::write(
            p.join("config.json"),
            r#"{"name":"probe","type":"app","version":"1.0.0"}"#,
        )
        .unwrap();
        Self(p)
    }
    fn source(&self, src: &str) {
        fs::write(self.0.join("src/main.lmk"), src).unwrap();
    }
    /// Allow a test to select a backend without changing process-wide state.
    fn build_command(&self, flags: &[&str]) -> Command {
        let mut cmd = Command::new(env!("CARGO_BIN_EXE_lmc"));
        cmd.arg("build")
            .arg(format!("--path={}", self.0.display()))
            .args(flags);
        cmd
    }
    fn build(&self, flags: &[&str]) -> Output {
        self.build_command(flags).output().unwrap()
    }
    fn run(&self) -> Output {
        self.execute(None)
    }
    /// Lost wakeups and missing loop checkpoints must fail the fixture
    /// instead of blocking every subsequent native test indefinitely.
    fn execute(&self, input: Option<&[u8]>) -> Output {
        self.execute_configured(input, |_| {})
    }

    /// Apply a test's environment only to its child process, keeping parallel
    /// test runners independent of each other's libuv configurations.
    fn execute_configured(
        &self,
        input: Option<&[u8]>,
        configure: impl FnOnce(&mut Command),
    ) -> Output {
        self.execute_with_limit(input, configure, 15)
    }

    /// Only explicitly resource-intensive test programs get an extended deadline.
    fn execute_with_limit(
        &self,
        input: Option<&[u8]>,
        configure: impl FnOnce(&mut Command),
        seconds: u64,
    ) -> Output {
        use std::io::Write;
        use std::process::Stdio;
        use std::time::{Duration, Instant};
        let mut command = Command::new(self.0.join("build/debug/probe"));
        configure(&mut command);
        if input.is_some() {
            command.current_dir(&self.0).stdin(Stdio::piped());
        }
        let mut child = command
            .env("LMK_ARENA_SIZE", "1024")
            .env("LMK_ARENA_STATS", "1")
            .stdout(Stdio::piped())
            .stderr(Stdio::piped())
            .spawn()
            .unwrap();
        if let Some(bytes) = input {
            child.stdin.take().unwrap().write_all(bytes).unwrap();
        }
        let deadline = Instant::now() + Duration::from_secs(seconds);
        while child.try_wait().unwrap().is_none() {
            if Instant::now() >= deadline {
                child.kill().unwrap();
                let output = child.wait_with_output().unwrap();
                panic!(
                    "native test timed out: {}",
                    String::from_utf8_lossy(&output.stderr)
                );
            }
            std::thread::sleep(Duration::from_millis(10));
        }
        let output = child.wait_with_output().unwrap();
        if output.status.success() {
            let err = String::from_utf8_lossy(&output.stderr);
            assert!(
                err.contains(" active=0 reserved=0 ")
                    && err
                        .lines()
                        .filter(|line| line.starts_with("Landmark arenas "))
                        .all(|line| line.contains(" active=0 reserved=0 ")),
                "Leaked lifetime or missing arena report: {err}"
            );
        }
        output
    }
    fn fail(&self, src: &str, expected: &str) {
        self.source(src);
        let output = self.build(&["--debug"]);
        assert!(!output.status.success());
        let err = String::from_utf8_lossy(&output.stderr);
        assert!(
            err.contains(expected) && !err.contains("panicked at"),
            "{err}"
        );
    }
}
impl Drop for Project {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}
fn success(output: Output) -> String {
    let err = String::from_utf8_lossy(&output.stderr);
    assert!(
        output.status.success()
            && !err.contains("Sanitizer")
            && !err.contains("runtime error:")
            && !err.contains("ERR_RUNTIME"),
        "{err}"
    );
    String::from_utf8(output.stdout).unwrap()
}
/// Rebuild the same package in place to exercise backend cache invalidation.
/// Both implementations must satisfy the same lane and UTF-8 boundary checks.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn simd_vectors_and_utf8() {
    let p = Project::new("simd");
    let flags = ["--debug", "--sanitize", "-O3"];
    p.source(include_str!("fixtures/simd.lmk"));
    for scalar in [true, false] {
        let mut cmd = p.build_command(&flags);
        cmd.env("LMK_NO_SIMD", if scalar { "1" } else { "0" });
        success(cmd.output().unwrap());
        let output = success(p.run());
        if scalar {
            assert_eq!(output, "false\n");
        } else if cfg!(any(target_arch = "x86_64", target_arch = "aarch64")) {
            assert_eq!(output, "true\n");
        }
    }
    for (body, error) in [
        (
            "let a = Array[byte]::ofSize(__local, 15); let x = U8x16::load(a, 0);",
            "SIMD array",
        ),
        (
            "let a = F32x4::splat(1.0 as float32); let x = a[-1];",
            "SIMD lane",
        ),
        ("let a: F64x2; let x = a[2];", "SIMD lane"),
        (
            "let a: I32x4; let mut b = Array[int32]::ofSize(__local, 4); a.store(b, int::max());",
            "SIMD array",
        ),
    ] {
        p.source(&format!(
            r#"import "std:math/simd"; fn main() {{ {body} }}"#
        ));
        success(p.build(&flags));
        let output = p.run();
        let err = String::from_utf8_lossy(&output.stderr);
        assert!(
            !output.status.success()
                && err.contains(error)
                && !err.contains("Sanitizer")
                && !err.contains("runtime error:"),
            "{err}"
        );
    }
}

/// Borrowing a parameter or an embedded field must keep that binding alive
/// across a return and yield. Reusing its spelling in a different function
/// must not allocate another cell or prevent scalar getter inlining.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn scoped_borrows_and_scalar_projections() {
    let p = Project::new("projections");
    p.source(include_str!("fixtures/projections.lmk"));
    for level in ["-O0", "-O2", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "ok\n");
        let c = fs::read_to_string(p.0.join("dist/probe.lmk.c")).unwrap();
        let body = |name: &str| c.split_once(name).unwrap().1.split_once("\n}").unwrap().0;
        assert!(body("_borrow(").contains("lm_cell("));
        assert!(body("_borrowField(").contains("lm_cell("));
        assert!(!body("_compute(").contains("lm_cell("));
        assert!(!body("_scalar(").contains("lm_cell("));
        for name in ["_getter_", "_scalar(", "_title_", "_items_"] {
            assert_eq!(body(name).contains("LM_TRACE("), level == "-O0");
        }
        assert!(body("_formatted_").contains("LM_TRACE("));
        for (caller, getter, field) in [
            ("_projectedTitle(", "_title_", ".f_label"),
            ("_projectedItems(", "_items_", ".f_data"),
        ] {
            let code = body(caller);
            assert_eq!(code.contains(getter), level == "-O0");
            assert_eq!(code.contains(&format!("){field};")), level != "-O0");
            assert!(code.contains("lm_return_hold("));
        }
        assert_eq!(
            body("_compute(").contains("lm_unwinding_on("),
            level != "-O0"
        );
    }
}

#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn references_operators_and_comptime() {
    let p = Project::new("values");
    p.source(include_str!("fixtures/values.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "130\n");
        let c = fs::read_to_string(p.0.join("dist/probe.lmk.c")).unwrap();
        assert!(c.contains("int32_t * v_") && c.contains(" = NULL;"));
        assert!(!c.contains("_factorial") && c.matches("_total(").count() <= 1);
        assert!(c.contains("_scaled_ct_0") && c.contains("_scaled_ct_1"));
    }
    for (body, error) in [
        (
            "let v: Ref[int]; let x = v.deref().unwrap();",
            "Called unwrap",
        ),
        ("let a=[1]; let x=a[2];", "out of bounds"),
        ("let x=9223372036854775807; let y=x+1;", "Integer overflow"),
        ("let x=0; let y=1/x;", "Division by zero"),
        ("let x=0.0; let y=1.0/x;", "Division by zero"),
        ("let x=1; let y=x << -1;", "Invalid shift"),
        ("let x: fn(int); x(1);", "Unassigned callback"),
        ("let x=4; let r=ref x; r.set(1);", "Invalid reference write"),
        (
            "let p=Ref::of(__local, 4);p.lock();p.set(5);",
            "Invalid reference write",
        ),
        (
            "let p=Ref::of(__local, 4);delete(p);p.set(1);",
            "Invalid reference write",
        ),
    ] {
        p.source(&format!("fn main(){{{body}}}"));
        success(p.build(&["--debug", "--sanitize", "-O3"]));
        let output = p.run();
        let err = String::from_utf8_lossy(&output.stderr);
        assert!(
            !output.status.success()
                && err.contains(error)
                && !err.contains("Sanitizer")
                && !err.contains("runtime error:"),
            "{err}"
        );
    }
}
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn test_package() {
    let p = Project::new("app");
    // Build the isolated app against the same verified dependency graph
    // that lmc get prepared for the example project.
    for file in ["config.json", "lmk.lock"] {
        fs::copy(format!("test/{file}"), p.0.join(file)).unwrap();
    }
    fs::create_dir_all(p.0.join("src/helpers")).unwrap();
    for file in ["main.lmk", "demo.lmk", "helpers/text.lmk"] {
        fs::copy(format!("test/src/{file}"), p.0.join("src").join(file)).unwrap();
    }
    for flags in [
        &["--debug", "--sanitize", "-O0"][..],
        &["--debug", "--sanitize", "-O0"],
        &["--release", "--sanitize", "-O1"],
        &["--release", "--sanitize", "-O2"],
        &["--release", "--sanitize", "-O3"],
    ] {
        success(p.build(flags));
        let exe = p.0.join(if flags[0] == "--debug" {
            "build/debug/nemesys_test"
        } else {
            "build/release/nemesys_test"
        });
        let out = success(
            Command::new(&exe)
                .args(["a b", "🗺", ""])
                .env("LMK_ARENA_SIZE", "1024")
                .env("LMK_ARENA_STATS", "1")
                .output()
                .unwrap(),
        );
        assert_eq!(
            out,
            format!(
                "Str is \"Hello🗺   from Landmark!\".\nYeah bro\n{}\na b\n🗺\n\nHo hish h\nJoJo. Konno Dio-sama desu?\n33\n380000\n",
                exe.display()
            )
        );
    }
}
#[test]
#[ignore = "requires the Landmark standard library"]
fn rejects_invalid_programs() {
    let p = Project::new("negative");
    for (source, msg) in [
        (
            "comptime fn recurse(n:int):int{return recurse(n+1);} fn main(){let n=recurse(0);}",
            "recursion limit",
        ),
        ("fn main(){let x=null;}", "Use None"),
        ("fn main(){let x=undefined;}", "Use None"),
        ("fn main(){let x:Ref[Ref[int]];}", "constraint"),
        (
            "fn main(){let x=Ref[int]::of(__local, 2);let y:int=x.deref();}",
            "Expected int",
        ),
        (
            "class C { #operator(\"+\") fn bad(this):int {return 1;} } fn main(){}",
            "arity",
        ),
        ("fn main(){let x=ref 5;}", "addressable"),
        ("fn main(){let x:int=true;}", "Expected int"),
        ("fn main(){let x=1; x+=1;}", "mutable"),
        ("fn main(){1+=2;}", "mutable"),
        (
            "fn main(){let x: Option[int] = None; let y=match x {None=>1,};}",
            "Non-exhaustive",
        ),
        ("fn main(){if 1 {}}", "boolean"),
        (
            "fn f():int {if true{return 1;}} fn main(){}",
            "Missing return",
        ),
        ("fn main(){let x = missing;}", "Unknown identifier"),
        ("fn main(){let a: Array[int]=[1,false];}", "Expected int"),
        ("fn main(){let x=tuple(1,2); let y=x.$2;}", "Unknown field"),
        ("fn main(){let x=comptime(1/0);}", "division by zero"),
        (
            "fn main(){let x=comptime(Option[int]::None.unwrap());}",
            "Called unwrap",
        ),
        (
            "fn main(){let x=comptime(Option[Ref]::None);}",
            "concrete enum argument",
        ),
        (
            "fn main(){let x=comptime(match Option[int]::None {Some(n)=>n,});}",
            "Non-exhaustive",
        ),
        ("fn main(){let mut x=3;let y=comptime(x);}", "not known"),
        (
            "fn main(){let x=comptime(Console::printLine(\"no\"));}",
            "Runtime-only",
        ),
        (
            "comptime fn spin():int{forever{}} fn main(){let n=spin();}",
            "quota",
        ),
        (
            "fn main(){comptime let mut x=3;let mut y=1;x=y;}",
            "not known",
        ),
        (
            "fn main(){comptime let mut x=3;let mut y=true;if y{x+=1;}}",
            "Cannot modify",
        ),
        (
            "fn main(){let x=comptime(9223372036854775807+1);}",
            "overflow",
        ),
        (
            "fn main(){let x=Ref[int]::of(__local, 5);let y:Ref[string]=x;}",
            "Expected Ref",
        ),
    ] {
        p.fail(source, msg);
    }
}

#[test]
#[ignore = "requires the Landmark SDK"]
fn library_exports_and_tool_errors() {
    let p = Project::new("library");
    fs::write(
        p.0.join("config.json"),
        r#"{"name":"probe","type":"library"}"#,
    )
    .unwrap();
    fs::write(
        p.0.join("src/lib.lmk"),
        "export fn read(value: Ref[int32]): Ref[int32] { return value; }",
    )
    .unwrap();
    success(p.build(&["--debug"]));
    let out = p.0.join("build/debug");
    assert!(out.join("libprobe.a").exists());
    let header = fs::read_to_string(out.join("probe.lmk.h")).unwrap();
    assert!(header.contains("int32_t * lm_export_read(int32_t *"));
    let include = sdk_root().join("runtime/include");
    fs::write(
        p.0.join("client.c"),
        r#"#include "probe.lmk.h"
_Static_assert(_Generic(&lm_export_read, int32_t *(*)(int32_t *): 1, default: 0), "Ref ABI");
int main(void){int32_t x=17;return lm_export_read(NULL)!=NULL || lm_export_read(&x)!=&x;}"#,
    )
    .unwrap();
    success(
        Command::new("cc")
            .current_dir(&p.0)
            .arg("-std=gnu17")
            .arg("-I")
            .arg(include)
            .arg("-I")
            .arg(&out)
            .arg("client.c")
            .arg(out.join("libprobe.a"))
            .args(["-o", "client"])
            .output()
            .unwrap(),
    );
    success(Command::new(p.0.join("client")).output().unwrap());
    let failed = Command::new(env!("CARGO_BIN_EXE_lmc"))
        .env("CC", "/usr/bin/false")
        .arg("build")
        .arg(format!("--path={}", p.0.display()))
        .output()
        .unwrap();
    assert!(!failed.status.success());
}

#[test]
fn dependency_identity_and_constraints() {
    use landmark_frontend::{config::*, resolver::uri_to_file_path};
    let p = Project::new("versions");
    let dir = p.0.join("lib/math/7");
    fs::create_dir_all(dir.join("src")).unwrap();
    fs::write(
        dir.join("config.json"),
        r#"{"name":"math","versionCode":7,"version":"1.2.3"}"#,
    )
    .unwrap();
    fs::write(
        p.0.join("config.json"),
        r#"{"name":"app","dependencies":[{"name":"math","version":"^1.0","versionCode":7}]}"#,
    )
    .unwrap();
    let root = p.0.to_str().unwrap();
    let config = BuildConfig::new(root, CompilerPaths::from_root(root));
    assert_eq!(
        uri_to_file_path("math:core", root, &config).unwrap(),
        dir.join("src/core.lmk").to_str().unwrap()
    );
    let mut m = PackageManifest::read_from(root).unwrap();
    assert_eq!(
        m.resolve(&config.paths.lib, "math").unwrap().identity,
        "math@7-1.2.3"
    );
    m.dependencies[0].version = "1.2.2".into();
    assert!(m
        .resolve(&config.paths.lib, "math")
        .unwrap_err()
        .contains("requires"));
    m.dependencies[0].version = "!invalid".into();
    assert!(m
        .resolve(&config.paths.lib, "math")
        .unwrap_err()
        .contains("Unsupported"));
    // The missing-slot check needs a valid constraint to reach the cache.
    m.dependencies[0].version = "^1.0".into();
    m.dependencies[0].version_code = Some(9);
    assert!(m
        .resolve(&config.paths.lib, "math")
        .unwrap_err()
        .contains("Cannot read manifest"));
    m.dev_dependencies = m.dependencies.clone();
    assert!(m.validate().unwrap_err().contains("Duplicate"));
}

#[test]
fn transitive_dependency_conflict() {
    use landmark_frontend::{ast::AstArena, parser::Parser};
    let p = Project::new("conflict");
    for (name, code, deps, source) in [
        ("common", 1, "[]", ""),
        ("common", 2, "[]", ""),
        (
            "other",
            3,
            r#"[{"name":"common","versionCode":2}]"#,
            "import \"common:data\";",
        ),
    ] {
        let dir = p.0.join(format!("lib/{name}/{code}"));
        fs::create_dir_all(dir.join("src")).unwrap();
        fs::write(
            dir.join("config.json"),
            format!(r#"{{"name":"{name}","versionCode":{code},"dependencies":{deps}}}"#),
        )
        .unwrap();
        fs::write(dir.join("src/data.lmk"), source).unwrap();
    }
    let manifest=serde_json::from_str(r#"{"name":"app","dependencies":[{"name":"common","versionCode":1},{"name":"other","versionCode":3}]}"#).unwrap();
    p.source("import \"common:data\"; import \"other:data\";");
    fs::create_dir_all(p.0.join("std")).unwrap();
    fs::write(p.0.join("std/std.lmk"), "").unwrap();
    let mut parser = Parser::new(p.0.to_str().unwrap(), manifest);
    parser
        .parse_file(
            &mut AstArena::new(),
            p.0.join("src/main.lmk").to_str().unwrap(),
            true,
            "app::main",
        )
        .unwrap();
    assert!(parser
        .diagnostics
        .iter()
        .any(|d| d.message.contains("Conflicting dependency versions")));
}

/// Exercise scheduling through the installed runtime, including shared
/// results and work that outlives the entry point.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn task_continuations() {
    let p = Project::new("tasks");
    p.source(include_str!("fixtures/tasks.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(
            success(p.run()),
            "caller\nproducer\nsibling\nproducer\nready\ncancelled\ndrained\n"
        );
        let c = fs::read_to_string(p.0.join("dist/probe.lmk.c")).unwrap();
        assert!(
            c.contains("lm_await_into(")
                && c.contains("lm_spawn(")
                && c.contains("lm_task_cancel(")
                // The spin loop checks cancellation and charges its scheduler
                // budget through the same frame-local poll, even on continue.
                && c.contains("lm_task_poll(frame.task)")
                && c.contains("lm_trace_position(&frame,")
        );
        assert!(!c.contains("uv_run("));
    }
    for (body, msg) in [
        ("let t:Task[int]; await t;", "unassigned task"),
        ("await sleep(__local, -1);", "Negative sleep"),
        ("let slot=new[Task[int]](__local); let t=spawn(__local, fn():int{ let me=slot.deref().unwrap(); return await me; });slot.set(t); await t;", "Cyclic task wait"),
        ("let f:fn(); spawn(__local, f);","Unassigned task callback"),
    ] {
        p.source(&format!("fn main(){{{body}}}"));
        success(p.build(&["--debug","--sanitize","-O3"]));
        let result=p.run();
        let err=String::from_utf8_lossy(&result.stderr);
        assert!(!result.status.success() && err.contains(msg) && !err.contains("Sanitizer"),"{err}");
    }
    p.fail("fn main(){ await 42; }", "await expects Task");
    p.fail(
        "fn main(){let x=comptime(await sleep(__local, 0));}",
        "Cannot await",
    );
    p.fail("fn main(){let x:int=sleep(__local, 0);}", "Expected int");
    p.fail(
        "fn main(){let x=spawn(__local, fn(n:int):int{return n;});}",
        "No compatible",
    );
}

/// Compare ordered updates to a dense reference model. Include both
/// optimization extremes to catch aliasing errors in shared slot arrays.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn ordered_collections() {
    let p = Project::new("ordered");
    p.source(include_str!("fixtures/ordered.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "3 tests passed\n");
    }
    p.fail(
        r#"import "std:collection/ordered"; fn main(){let s=BTreeSet[float64]::new(__local);}"#,
        "violates constraint",
    );
}

/// Exercise the public Landmark APIs and both optional system providers.
/// Rebuild a prelude-only app in the same directory to verify that an
/// earlier provider selection cannot leak through the native cache.
#[test]
#[ignore = "requires the Landmark SDK, libuv and libxml2"]
fn standard_library_foundations() {
    let p = Project::new("foundations");
    p.source(include_str!("fixtures/foundations.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "9 tests passed\n");
    }
    p.source("fn main(){Console::printLine(int::one() as string);}");
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    assert_eq!(success(p.run()), "1\n");

    p.source(
        r#"import "std:test";
        fn single(){expect(int::one() == 1,"one");}
        fn main(){let mut t:TestSuite;t.run("single",single);t.finish();}"#,
    );
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    assert_eq!(success(p.run()), "1 test passed\n");

    // Recoverable assertions must allow later tests to run and signal
    // a failing exit status when the suite is finished.
    p.source(
        r#"import "std:test";
        fn failCase(){expect(false,"bad value");}
        fn nextCase(){Console::printLine("continued");}
        fn main(){let mut t:TestSuite;t.run("first {0}",failCase);t.run("next",nextCase);t.finish();}"#,
    );
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    let output = p.run();
    let stdout = String::from_utf8_lossy(&output.stdout);
    let stderr = String::from_utf8_lossy(&output.stderr);
    assert!(
        !output.status.success()
            && stdout.contains("FAIL first {0}\nbad value\n")
            && stdout.contains("bad value")
            && stdout.contains("continued")
            && stderr.contains("Test suite failed")
            && !stderr.contains("Sanitizer"),
        "{stdout} {stderr}"
    );
}

/// A completer can outlive the producing frame and wake many consumers.
/// Reject attempts to bypass its type or take over an arbitrary task.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn task_completer() {
    let p = Project::new("completer");
    p.source(include_str!("fixtures/completer.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "completed\n");
    }
    p.fail(
        r#"fn main(){let c=TaskCompleter[int]::new(__local); c.complete("wrong");}"#,
        "No compatible function",
    );
    p.fail(
        "fn main(){let c=TaskCompleter[int]::new(__local); c.complete();}",
        "No compatible function",
    );
    p.fail(
        "fn main(){TaskCompleter[Unit]::resolvePending(sleep(__local,1),await sleep(__local,0));}",
        "exclusive",
    );
    p.fail(
        "class Guard {} impl Droppable for Guard {fn drop(this){}} fn main(){let c=TaskCompleter[Option[Guard]]::new(__local);}",
        "cannot own a Droppable",
    );
    p.source("fn main(){let c=TaskCompleter[int]::new(__local); await c.task();}");
    success(p.build(&["--debug", "--sanitize", "-O0"]));
    let output = p.run();
    let err = String::from_utf8_lossy(&output.stderr);
    assert!(
        !output.status.success()
            && err.contains("unfinished Landmark tasks")
            && !err.contains("Sanitizer"),
        "{err}"
    );
}

/// Pair positive staging cases with escape and width diagnostics. Check
/// optimization at the C boundary before the host compiler can prune code.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn staged_storage_and_specialization() {
    let p = Project::new("staging");
    p.source(include_str!("fixtures/staging.lmk"));
    for level in ["-O0", "-O2", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "12\n");
        let c = fs::read_to_string(p.0.join("dist/probe.lmk.c")).unwrap();
        assert_eq!(c.contains("_unusedDeclaration"), level == "-O0");
        assert_eq!(c.contains("unreachable branch"), level == "-O0");
        assert!(c.contains("_scaled_7_Counter_ct_") && c.contains("_scaled_7_Counter("));
    }
    for (src,msg) in [
        ("fn main(){let p=comptime(Ref[int]::of(__local, 3));}", "cannot escape"),
        ("fn main(){let x=comptime(tuple(1,new[int](__local)));}", "cannot escape"),
        ("comptime {let x=1;let r=ref x;r.set(2);} fn main(){}", "reference write"),
        ("comptime {let r=copy(__local, 5);delete(r);r.set(2);} fn main(){}", "Invalid compile-time reference"),
        ("comptime {let mut n:byte=255; n+=1;} fn main(){}", "overflow"),
        ("comptime {let mut n:uint128=340282366920938463463374607431768211455; n+=1;} fn main(){}", "overflow"),
        ("fn repeat[type T](x:T,y:T):T{return x;} fn main(){let a=repeat(1,true);}","Conflicting types"),
        ("type One[type T]=Option[T]; fn main(){let x:One;}","expects 1 type"),
        ("class A {public fn read(comptime this):int{return 0;}} fn main(){let a:A;let n=a.read();}", "this must be known at compile time"),
        ("class A {public fn edit(comptime mut this){}} fn main(){comptime let a=A{};a.edit();}", "comptime receiver cannot be mutable"),
    ]{p.fail(src,msg);}
}

/// A type name and a global can appear in two separately imported modules.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn module_identity_and_base_contracts() {
    let p = Project::new("modules");
    for (module, n) in [("left", 11), ("right", 31)] {
        fs::write(
            p.0.join(format!("src/{module}.lmk")),
            format!(
                r#"
        class Item {{ public n: int; }}
        let amount={n};
        fn make():Item {{return Item {{n:amount}};}}
        impl Item {{ public fn read(this):int{{return this.n;}} }}
        "#
            ),
        )
        .unwrap();
    }
    p.source(
        r#"
        import "self:left" as l;
        import "self:right" as r;
        fn main() {
            let a: l::Item=l::make();
            let b: r::Item=r::make();
            if a.read()!=l::amount || b.read()!=r::amount {panic("wrong module");}
            Console::printLine((a.read()+b.read()) as string);
        }
    "#,
    );
    success(p.build(&["--debug", "-O2", "--sanitize"]));
    assert_eq!(success(p.run()), "42\n");
    p.fail(
        r#"import "self:left" as l; import "self:right" as r; fn main(){let a:l::Item=r::make();}"#,
        "Expected",
    );
    p.fail(
        "base Reader {fn get(this):int;} class C{} impl Reader for C{} fn main(){}",
        "must implement",
    );
    p.fail("base Reader[type T]{fn get(this):T;} class C{} impl Reader[int] for C {fn get(this):string{return \"a\";}} fn main(){}","matching signature");
}

/// Generate a private loopback identity for this run. No keys are checked
/// into the SDK and the tests do not contact a public certificate authority.
fn loopback_identity(p: &Project) {
    fs::write(
        p.0.join("cert.cnf"),
        "[req]\ndistinguished_name=dn\nprompt=no\nx509_extensions=ext\n\
         [dn]\nCN=localhost\n[ext]\nsubjectAltName=DNS:localhost,IP:127.0.0.1\n\
         basicConstraints=critical,CA:TRUE\n",
    )
    .unwrap();
    success(
        Command::new("openssl")
            .current_dir(&p.0)
            .args([
                "req",
                "-x509",
                "-newkey",
                "rsa:2048",
                "-nodes",
                "-days",
                "1",
                "-keyout",
                "local.key",
                "-out",
                "local.pem",
                "-config",
                "cert.cnf",
            ])
            .output()
            .unwrap(),
    );
}

/// The external peer verifies HTTP/1 framing and HTTP/2 multiplexing on
/// plaintext and ALPN listeners, then checks both arena shutdown reports.
#[test]
#[ignore = "requires the SDK, OpenSSL 3, libnghttp2 >= 1.64 and Node.js"]
fn http_protocols() {
    let p = Project::new("http_protocols");
    loopback_identity(&p);
    p.source(include_str!("fixtures/http_server.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        // The ABI descriptors are read only at the completed-message
        // handoff, independent of how many layers inspect the request.
        let c = fs::read_to_string(p.0.join("dist/probe.lmk.c")).unwrap();
        for getter in ["lm_http_method(", "lm_http_target(", "lm_http_body("] {
            assert_eq!(c.matches(getter).count(), 1, "{getter}");
        }
        assert_eq!(c.matches("lm_http_component(").count(), 1);
        let client = Command::new("node")
            .arg(concat!(env!("CARGO_MANIFEST_DIR"), "/tests/http.cjs"))
            .arg(p.0.join("build/debug/probe"))
            .current_dir(&p.0)
            .output()
            .unwrap();
        assert_eq!(success(client), "ok\n");
    }
}

/// Verify both TLS versions, peer identities and application protocols.
#[test]
#[ignore = "requires the Landmark SDK, libuv, OpenSSL 3 and the openssl CLI"]
fn tls_streams() {
    let p = Project::new("tls");
    loopback_identity(&p);
    p.source(include_str!("fixtures/tls.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.execute(Some(b""))), "ok\n");
    }

    // Check the documented client and server against the same identity.
    let guide = standard_library_guide();
    let example = guide
        .split_once("### TLS streams")
        .unwrap()
        .1
        .split_once("```landmark")
        .unwrap()
        .1
        .split_once("```")
        .unwrap()
        .0;
    p.source(example);
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    assert_eq!(success(p.execute(Some(b""))), "x\n");

    // Importing type definitions alone must not require a provider installation.
    p.source(r#"import "std:net/tls"; fn main(){Console::printLine("plain");}"#);
    success(
        p.build_command(&["--debug", "--sanitize", "-O3"])
            .env("LMK_OPENSSL", p.0.join("missing"))
            .output()
            .unwrap(),
    );
    assert_eq!(success(p.run()), "plain\n");
}

/// Exercise real timers, local sockets, handle passing, file operations,
/// host snapshots and unsafe boundaries against a private shared library.
#[test]
#[ignore = "requires the Landmark SDK, libuv and a Unix host C compiler"]
fn libuv_services() {
    let p = Project::new("libuv");
    for body in [
        r#"import "std:io/library"; fn main(){let m=DynamicLibrary::open(__local,"x");}"#,
        r#"import "std:async/loop"; fn main(){let t=EventLoop::poll(__local,0,1);}"#,
        r#"import "std:async/loop"; fn main(){let n=EventLoop::backendDescriptor();}"#,
        r#"import "std:io/process"; fn main(){Process::disableStdioInheritance();}"#,
        r#"fn main(){let f:File; let n=f.descriptor();}"#,
    ] {
        p.fail(body, "requires an unsafe");
    }
    fs::write(p.0.join("fixture.c"), "int fixture_value = 42;").unwrap();
    success(
        Command::new(std::env::var_os("CC").unwrap_or_else(|| "cc".into()))
            .current_dir(&p.0)
            .args(["-shared", "-fPIC", "fixture.c", "-o", "fixture.so"])
            .output()
            .unwrap(),
    );
    p.source(include_str!("fixtures/libuv.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.execute(Some(b""))), "ok\n");
    }
}

#[test]
#[ignore = "requires the Landmark SDK, libuv and local sockets"]
fn io_objects() {
    let p = Project::new("io");
    p.fail("fn main(){let fake = TcpConnection {};}", "Opaque type");
    p.source(include_str!("fixtures/io.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.execute(Some(b"input"))), "ok");
    }
}

/// Visibility follows the lexical type and namespace across both execution
/// stages. A public method can create a private representation. Outside code
/// cannot bypass it by importing an alias, borrowing, or staging an expression.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn visibility_and_mutation() {
    let p = Project::new("visibility");
    fs::write(
        p.0.join("src/vault.lmk"),
        r#"
        internal let hidden=3;
        internal class Local {}
        internal fn secret():int{return 3;}
        final class Sealed {}
        class Vault {
            exclusive contents: int;
            classified revision: int;
            public final id: int;
            internal public fn implementation(this): int {return this.contents;}
            exclusive fn privateValue(this):int{return this.contents;}
            public fn read(this):int{return this.privateValue();}
        }
        impl Vault {
            public fn make(n:int):Self {return Self {contents:n,revision:2,id:1};}
            public fn capture(this):fn()=>int {return fn():int{return this.contents;};}
        }
    "#,
    )
    .unwrap();
    let import = r#"import "self:vault" as v;"#;
    p.source(&format!(
        "{import} {}",
        r#"
        fn main(){
            let item = Vault::make(42);
            let callback = item.capture();
            if item.read()!=42 || callback()!=42 || item.id!=1 {panic("access");}
        }
    "#
    ));
    success(p.build(&["--debug", "--sanitize"]));
    success(p.run());
    for (body, error) in [
        ("let mut list:List[int]; list.count=1;", "exclusive"),
        ("let x=Vault::make(1); let y=x.contents;", "exclusive"),
        ("let x=Vault::make(1); let y=ref x.contents;", "exclusive"),
        (
            "let x=Ref::of(__local, Vault::make(1)); let y=x.deref().unwrap().contents;",
            "exclusive",
        ),
        ("let x=Vault{contents:1};", "exclusive"),
        ("let x=Vault::make(1); let y=x.revision;", "classified"),
        ("let x=Vault::make(1); x.privateValue();", "exclusive"),
        ("let x=Vault::make(1); x.implementation();", "internal"),
        ("let mut x=Vault::make(1); x.id=2;", "mutable"),
        ("let mut x=Vault::make(1); let y=ref x.id;", "addressable"),
        ("let x=v::hidden;", "internal"),
        ("let x:v::Local;", "internal"),
        ("let x=v::secret();", "internal"),
        ("let x=comptime(Vault{contents:1});", "exclusive"),
        ("let x=comptime(secret());", "internal"),
    ] {
        p.fail(&format!("{import} fn main(){{{body}}}"), error);
    }
    p.fail(
        &format!("{import} impl Sealed {{fn extra(this){{}}}} fn main(){{}}"),
        "final class",
    );
    p.fail(
        "class Boxed {exclusive n:int;} fn main(){let x=Boxed{n:1};}",
        "exclusive",
    );
    p.fail("class A {exclusive x:int;} impl A {fn build():Self{return Self{x:1};}} fn main(){let a=A::build();let c=fn():int{return a.x;};}","exclusive");
    p.fail(
        "class A {public final x:int;} comptime {let mut a=A{x:1};a.x=2;} fn main(){}",
        "final field",
    );
}

/// A witness joins a specific owner and a specific instantiation of a base.
/// Both the interpreter and the backend must check the whole relationship.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn concrete_generic_contracts() {
    let p = Project::new("contracts");
    let common = r#"
        base Accept[type T] {}
        type Maybe[type N] = Option[N];
        class Holder[type T] { public item:T; }
        impl Accept[Maybe[T]] for Holder {}
        fn check[type X == Accept[Option[T]],type T](item:X,value:T):T { return value; }
    "#;
    p.source(&format!(r#"{common}
        base Mapper[type T] {{fn apply[type Y == NumberType](this,f:fn(Self,T) => Y):Y;}}
        impl Mapper[int] for Holder[int] {{
            fn apply[type R == NumberType](this,f:fn(Holder[int],int) => R):R{{return f(this,this.item);}}
        }}
        fn main(){{
            let h=Holder[int]{{item:1}};
            let n=check(h,21);
            let m=comptime(check(Holder[int]{{item:2}},21));
            Console::printLine((n+m) as string);
        }}"#));
    success(p.build(&["--debug", "--sanitize", "-O2"]));
    assert_eq!(success(p.run()), "42\n");
    for call in [
        r#"check(Holder[int]{item:1},"wrong")"#,
        r#"comptime(check(Holder[int]{item:1},"wrong"))"#,
    ] {
        p.fail(
            &format!("{common} fn main(){{let bad={call};}}"),
            "violates constraint",
        );
    }
    p.fail(
        &format!("{common} impl Accept[Option[int]] for Holder[int] {{}} fn main(){{}}"),
        "Overlapping",
    );
    p.fail(
        &format!("{common} impl Accept[Option[T]] for Holder {{}} fn main(){{}}"),
        "Overlapping",
    );
    p.fail(&format!("{common} fn reject[type X != Accept[Maybe[int]]](a:X){{}} fn main(){{reject(Holder[int]{{item:1}});}}"),"violates constraint");
    p.fail("base A[type T]{} class C{} impl A[int] for C{} class Need[type T == A[string]]{} fn main(){let x:Need[C];}","violates constraint");
    p.fail(
        "base A[type T]{} class C{} impl A for C{} fn main(){}",
        "expects 1 type",
    );
    p.fail("base A {fn run[type T == NumberType](this,x:T);} class C{} impl A for C {fn run[type U](this,x:U){}} fn main(){}","matching signature");
    p.fail("base A {fn run(this,x:fn(Self) => int);} class C{} impl A for C {fn run(this,x:fn(int) => int){}} fn main(){}","matching signature");
    p.fail("class C[type T]{} impl C[int] {fn value(this):int{return 1;}} fn main(){let x:C[string];let y=x.value();}","compatible function");
}

/// The base owns its spelling. Applicability depends on arguments and the
/// requested conversion type, even for same-named method implementations.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn inherited_operators() {
    let p = Project::new("operators");
    p.source(include_str!("fixtures/traits.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "42\n");
    }
    let base = r#"base Add { #operator("+") fn add(this,x:int):Self; } class C{}"#;
    p.fail(&format!(r#"{base} impl Add for C {{#operator("-") fn add(this,x:int):Self{{return this;}}}} fn main(){{}}"#),"base requires +");
    p.fail(&format!(r#"{base} impl Add for C {{fn add(this,x:int):Self{{return this;}} fn add(this,x:boolean):Self{{return this;}}}} fn main(){{let c:C;let a=c+true;}}"#),"compatible operator");
    p.fail(&format!(r#"{base} impl Add for C {{fn add(this,x:int):Self{{return this;}}}} impl C {{#operator("+") fn plus(this,x:int):Self{{return this;}}}} fn main(){{}}"#),"Conflicting operator");
    p.fail(r#"class C{} impl Into[int] for C {fn into(this):int{return 1;}} fn main(){let c:C;let bad=c as byte;}"#,"No conversion");
    p.fail(
        r#"base A {#operator("[]=") fn set(this,k:int,v:int);} fn main(){}"#,
        "mut this",
    );
    p.fail(
        r#"class C{#operator("<") fn lt(this,n:int):int{return n;}} fn main(){}"#,
        "must return boolean",
    );
    p.fail(r#"class C{#operator("+") fn a(this,i:int16):Self{return this;} #operator("+") fn b(this,i:byte):Self{return this;}} fn main(){let c:C;let x=c+1;}"#,"Ambiguous operator");
    p.source(&format!(r#"{base} impl Add for C {{#operator("+") fn add(this,x:int):Self{{return this;}}}} fn main(){{let c:C;let x=c+1;}}"#));
    success(p.build(&["--debug"]));
    success(p.run());
}

#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn staged_layout_and_lookup_tables() {
    let p = Project::new("parity");
    p.source(include_str!("fixtures/parity.lmk"));
    for level in ["-O0", "-O1", "-O2", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "42\n");
    }
    p.fail(
        "class Cycle{public child:Cycle;} fn main(){let c:Cycle;}",
        "Recursive by-value",
    );
    p.fail(
        "fn main(){let table=comptime(Array[int]::ofSize(__local, 9999999999));}",
        "storage quota",
    );
    p.fail("fn bad(x:int):int{return 2/x;} fn middle():int{return bad(0);} fn main(){let a=comptime(middle());}","in comptime middle");
}

/// Function exits must reclaim all private arenas, including cyclic boxes
/// and tasks whose callbacks have resumed after suspension.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn arena_reclamation() {
    let p = Project::new("reclamation");
    p.source(include_str!("fixtures/reclamation.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "bounded\n");
    }
}

#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn deterministic_destruction() {
    let p = Project::new("destruction");
    p.source(include_str!("fixtures/destruction.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "clean\nfinal\n");
    }
}

#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn recoverable_errors() {
    let p = Project::new("errors");
    p.source(include_str!("fixtures/errors.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "handled\n");
    }
    p.fail("fn main(){raise(1);}", "violates constraint");
    p.fail(
        "fn main(){let v=catch(1,fn(n:int):boolean{return true;});}",
        "handler",
    );
    p.source(
        r#"fn leaf(){raise(Error::new("bad","E_TEST"));} fn outer(){leaf();} fn main(){outer();}"#,
    );
    success(p.build(&["--debug", "--sanitize"]));
    let result = p.run();
    let err = String::from_utf8_lossy(&result.stderr);
    assert!(
        !result.status.success()
            && err.contains("E_TEST")
            && err.contains("at leaf (main.lmk:")
            && err.contains("at outer (main.lmk:")
            && !err.contains("Sanitizer"),
        "{err}"
    );
}

#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn reflected_specializations() {
    let p = Project::new("reflection");
    p.source(include_str!("fixtures/reflection.lmk"));
    success(p.build(&["--debug", "--sanitize", "-O2"]));
    assert_eq!(success(p.run()), "Boxed[int]\n");
}

#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn structured_groups() {
    let p = Project::new("groups");
    p.source(include_str!("fixtures/groups.lmk"));
    success(p.build(&["--debug", "--sanitize", "-O2"]));
    assert_eq!(success(p.run()), "joined\n");
}

#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn dedicated_event_loops() {
    let p = Project::new("threads");
    p.source(include_str!("fixtures/threads.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        let default = success(p.execute_configured(None, |cmd| {
            cmd.env_remove("UV_THREADPOOL_SIZE");
        }));
        let (observed, expected) = default.trim().split_once('/').unwrap();
        assert_eq!(observed, expected);
        assert!((4..=64).contains(&expected.parse::<u32>().unwrap()));
        let custom = success(p.execute_configured(None, |cmd| {
            cmd.env("UV_THREADPOOL_SIZE", "1");
        }));
        assert_eq!(custom, format!("1/{expected}\n"));
    }
    for (declaration, body, message) in [
        (
            "fn read(p: Ref[int]): int { return 1; }",
            "read, copy(__local, 1)",
            "cannot transfer",
        ),
        (
            "class Boxed { public data: Array[int]; } fn read(p: Boxed): int {return 1;}",
            "read, Boxed { data: [1] }",
            "cannot transfer",
        ),
        (
            "fn give(): IntChannel { return IntChannel::new(__local, 1); }",
            "give",
            "cannot transfer",
        ),
        ("", "fn(): int { return x; }", "named function"),
    ] {
        p.fail(
            &format!(
                "{declaration} fn main() {{let x = 1; let t = Thread::start(__local, {body});}}"
            ),
            message,
        );
    }
    p.fail("fn read(q: IntChannel):int {return q.receive().unwrap();} fn main(){let t = parallel(__local, read, IntChannel::new(__local,1));}", "Worker isolation");
}

#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn isolated_workers() {
    let p = Project::new("workers");
    p.source(include_str!("fixtures/workers.lmk"));
    success(p.build(&["--debug", "--sanitize", "-O2"]));
    assert_eq!(success(p.run()), "isolated\n");
    p.fail(
        "fn read(p:Ref[int]):int{return 0;} fn main(){let t=parallel(__local, read,copy(__local, 1));}",
        "scalar",
    );
    p.fail(
        "fn main(){let t=parallel(__local, fn(n:int):int{return n;},1);}",
        "named function",
    );
    p.fail(
        "fn io(n:int):int{yieldNow();return n;} fn main(){let t=parallel(__local, io,1);}",
        "Worker isolation",
    );
}

#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn package_commands_and_native_cache() {
    let p = Project::new("locked");
    let lib = p.0.join("packages");
    let dep = p.0.join("math");
    fs::create_dir_all(dep.join("src")).unwrap();
    fs::write(
        dep.join("config.json"),
        r#"{"name":"math","versionCode":7,"version":"1.2.0","type":"library"}"#,
    )
    .unwrap();
    fs::write(dep.join("src/core.lmk"), "fn answer():int{return 42;}").unwrap();
    p.source("import \"math:core\"; fn main(){ Console::printLine(answer() as string); }");
    let cli = |args: &[&str]| {
        Command::new(env!("CARGO_BIN_EXE_lmc"))
            .current_dir(&p.0)
            .env("LMK_LIB", &lib)
            .args(args)
            .output()
            .unwrap()
    };
    success(cli(&["get", "math"]));
    let lock = fs::read(p.0.join("lmk.lock")).unwrap();
    success(cli(&["get"]));
    assert_eq!(lock, fs::read(p.0.join("lmk.lock")).unwrap());
    success(cli(&["build", "--debug"]));
    assert_eq!(success(p.run()), "42\n");
    let obj = p.0.join("build/debug/native/package.o");
    let original = fs::metadata(&obj).unwrap().modified().unwrap();
    success(cli(&["build", "--debug"]));
    assert_eq!(original, fs::metadata(&obj).unwrap().modified().unwrap());
    fs::write(&obj, "corrupt").unwrap();
    success(cli(&["build", "--debug"]));
    assert_eq!(success(p.run()), "42\n");
    let installed = lib.join("math/7/src/core.lmk");
    fs::write(&installed, "fn answer():int{return 43;}").unwrap();
    let result = cli(&["build", "--debug"]);
    assert!(
        !result.status.success() && String::from_utf8_lossy(&result.stderr).contains("lmk.lock")
    );
    assert!(!cli(&["get", "math"]).status.success());
    success(cli(&["get"]));
    success(cli(&["build", "--debug"]));
    assert_eq!(success(p.run()), "43\n");
    success(cli(&["remove", "math"]));
    assert!(installed.is_file());
    assert!(!cli(&["remove", "math"]).status.success());
    assert!(!cli(&["build", "--debug"]).status.success());
}

#[test]
#[ignore = "requires the Landmark SDK"]
fn source_diagnostics() {
    let p = Project::new("diagnostics");
    p.source("fn broken(){let x=missingFirst;}\nfn another(){let y=missingSecond;}\nfn main(){}");
    let out = p.build(&["--debug"]);
    let err = String::from_utf8_lossy(&out.stderr);
    assert!(
        !out.status.success()
            && err.contains("missingFirst")
            && err.contains("missingSecond")
            && err.contains("main.lmk:2:")
            && err.contains('^'),
        "{err}"
    );
}

/// The same concrete Context ABI governs explicit allocation, receiver
/// storage, deferred destruction and tasks that outlive their submitter.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn lifetime_contexts() {
    let p = Project::new("contexts");
    p.source(include_str!("fixtures/lifetimes.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "lifetimes\n");
        let c = fs::read_to_string(p.0.join("dist/probe.lmk.c")).unwrap();
        assert!(c.contains("LM_LIFETIME(") && c.contains("lm_object()"));
        assert!(!c.contains("LM_ROOT") && !c.contains("lm_collect"));
    }
    p.fail("fn main(){let p=new[int]();}", "No compatible function");
    p.fail("fn main(){let p=copy(0,1);}", "No compatible function");
    p.fail(
        "fn main(){let c=__object;}",
        "requires an enclosing receiver",
    );
    p.fail("fn main(){let c:Context;}", "explicit lifetime");
    p.fail("fn main(){let c=comptime(__local);}", "cannot escape");
}

/// Compile the first complete examples directly from the migration and
/// cancellation guides. This checks both call syntax and shutdown counts.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn documented_lifetimes_and_cancellation() {
    let p = Project::new("context_docs");
    for (guide, output) in [
        (include_str!("../docs/lifetimes.md"), ""),
        (
            include_str!("../docs/task-cancellation.md"),
            "Work cancelled\n",
        ),
    ] {
        let (_, sample) = guide.split_once("```landmark\n").unwrap();
        let (source, _) = sample.split_once("```").unwrap();
        p.source(source);
        success(p.build(&["--debug", "--sanitize", "-O0"]));
        assert_eq!(success(p.run()), output);
    }
}

#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn unicode_strings_and_formatting() {
    let p = Project::new("unicode_strings");
    p.source(include_str!("fixtures/strings.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "ok\n");
        // A fast result alone would not catch accidentally routing all
        // literal templates back through the dynamic parser. Inspect the
        // generated definitions before any native optimizer runs.
        let c = fs::read_to_string(p.0.join("dist/probe.lmk.c")).unwrap();
        let plans = c
            .split("lm_stack_probe(); LM_TRACE(")
            .filter(|body| body.starts_with("\"renderFormat\","))
            .filter(|body| body.contains("lm_join_text("))
            .collect::<Vec<_>>();
        assert!(plans.len() >= 2, "missing specialized format bodies");
        assert!(plans.iter().all(|body| !body.contains("_formatStep_")));
        assert!(!c.contains("_formatPlan_"), "planner escaped into runtime");
        assert!(c.contains("_formatStep_"), "missing runtime fallback");
    }
    let docs = standard_library_guide();
    let sample = docs
        .split_once("```landmark\n")
        .unwrap()
        .1
        .split_once("```")
        .unwrap()
        .0;
    p.source(sample);
    success(p.build(&["--debug", "--sanitize"]));
    assert_eq!(success(p.run()), "A🌊 = 65, 127754 (valid: true)\n");
    p.fail(
        r#"class Unknown {} fn main(){let x:Unknown; let s="{0}".format(__local,[1,x]);}"#,
        "Expected string",
    );
    p.fail(r#"fn main(){let x=[1,"two"];}"#, "Expected int");
    p.fail(
        r#"fn main(){let s=comptime("é".copyBytes(__local,0,1));}"#,
        "Invalid UTF-8 string range",
    );
}

/// A large catalog of known templates must leave space for ordinary
/// comptime calls. Keep each native stack frame small under sanitizers.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn formatting_specialization_budget() {
    let p = Project::new("format_budget");
    let mut source = String::from("fn twice(comptime n:int):int{return n*2;}\n");
    let mut main = String::from("fn main(){\n");
    for group in 0..55 {
        source.push_str(&format!("fn group{group}(){{\n"));
        for i in group * 10..group * 10 + 10 {
            source.push_str(&format!(
                "if \"key{i}={{0}}\".format(__local,[7])!=\"key{i}=7\"{{panic(\"key{i}\");}}\n"
            ));
        }
        source.push_str("}\n");
        main.push_str(&format!("group{group}();\n"));
    }
    main.push_str("Console::printLine(twice(21) as string);}");
    p.source(&(source + &main));
    success(p.build(&["--debug", "--sanitize", "-O0"]));
    assert_eq!(success(p.run()), "42\n");
    let c = fs::read_to_string(p.0.join("dist/probe.lmk.c")).unwrap();
    let plans = c.matches("LM_TRACE(\"renderFormat\",").count();
    assert!((1..550).contains(&plans), "expected bounded specialization");
}

/// Exercise C-owned storage, a synchronous borrowed byte span, a mutable
/// scalar output and deterministic release across the optimizer levels.
#[test]
#[ignore = "requires the Landmark SDK and a host C compiler"]
fn c_interop() {
    let p = Project::new("foreign");
    let config = include_str!("../examples/ffi/config.json").replace("ffi_demo", "probe");
    fs::write(p.0.join("config.json"), &config).unwrap();
    for file in ["counter.c", "counter.h"] {
        fs::copy(
            format!("examples/ffi/src/{file}"),
            p.0.join("src").join(file),
        )
        .unwrap();
    }
    let demo = include_str!("../examples/ffi/src/main.lmk");
    p.source(demo);
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "Count = 2\n");
    }
    // A changed C header must be checked even when package.o is cached.
    let header = p.0.join("src/counter.h");
    fs::write(
        &header,
        include_str!("../examples/ffi/src/counter.h")
            .replace("uint64_t *result", "uint32_t *result"),
    )
    .unwrap();
    let output = p.build(&["--debug", "--sanitize", "-O3"]);
    assert!(!output.status.success());
    fs::write(&header, include_str!("../examples/ffi/src/counter.h")).unwrap();

    // libc, an aliased symbol, C strings and null scalar pointers.
    fs::write(
        p.0.join("src/check.h"),
        r#"#pragma once
static inline int32_t check_pointer(int32_t *p) { return p ? *p : -1; }
"#,
    )
    .unwrap();
    let bindings = r#"
    #header("string.h") #symbol("strlen") #cSize("return")
    unsafe foreign fn byteCount(value: string): uint;
    #header("stdlib.h") #cSize("bytes") unsafe foreign fn malloc(bytes:uint):any;
    #header("stdlib.h") unsafe foreign fn free(value:any);
    #header("check.h") unsafe foreign fn check_pointer(value: Ref[int32]): int32;
    unsafe fn length(value: string): uint { return byteCount(value); }
    "#;
    p.source(&format!(
        r#"{bindings}
    fn main() {{
        let empty: Ref[int32];
        unsafe {{
            let raw = malloc(32);
            defer free(raw);
            let label = "🌊x";
            if length(label) != 5 || length("") != 0 || check_pointer(empty) != -1 {{panic("FFI");}}
        }}
    }}"#
    ));
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    success(p.run());

    for (body, msg) in [
        ("fn main(){byteCount(\"x\");}", "requires an unsafe"),
        ("fn main(){length(\"x\");}", "requires an unsafe"),
        (
            "fn main(){unsafe {length(\"x\");} length(\"x\");}",
            "requires an unsafe",
        ),
        (
            "fn main(){unsafe {let f=fn(){length(\"x\");}; f();}}",
            "requires an unsafe",
        ),
        (
            "fn main(){unsafe {let f=byteCount;}}",
            "Cannot use unsafe function",
        ),
        (
            "fn main(){let x=comptime(byteCount(\"x\"));}",
            "Runtime-only",
        ),
        ("fn main(){let x=comptime(length(\"x\"));}", "Runtime-only"),
        (
            "fn main(){unsafe {let inner=2;} let x=inner;}",
            "Unknown identifier",
        ),
        (
            "fn main(){unsafe {byteCount(15);}}",
            "No compatible function",
        ),
        (
            "#header(\"string.h\") unsafe foreign fn strlen(s: string): int32; fn main(){}",
            "Conflicting C contracts",
        ),
    ] {
        p.fail(&format!("{bindings}{body}"), msg);
    }
    for (decl, msg) in [
        (
            "class Owner {} impl Droppable for Owner {internal unsafe fn drop(this) {}}",
            "match its unsafe contract",
        ),
        (
            "unsafe comptime fn hidden():int{return 0;}",
            "Unsafe functions cannot be comptime",
        ),
        (
            r#"#header("x.h") #cMutable("x") unsafe foreign fn bad(x:int);"#,
            "#cMutable requires unique Array[byte] parameters",
        ),
        (
            r#"#header("x.h") #cMutable("x,x") unsafe foreign fn bad(x:Array[byte]);"#,
            "#cMutable requires unique Array[byte] parameters",
        ),
        (
            r#"#header("x.h") #cMutable("missing") unsafe foreign fn bad(x:Array[byte]);"#,
            "#cMutable requires unique Array[byte] parameters",
        ),
        ("foreign fn bad();", "require unsafe foreign fn"),
        ("unsafe foreign fn bad();", "require #header"),
        ("#header(\"bad.h\") unsafe foreign fn bad(){}", "bodyless"),
        (
            "#header(\"bad.h\") unsafe foreign fn bad[type T](x:T);",
            "non-generic",
        ),
        (
            "#header(\"bad.h\") unsafe foreign fn bad(x:List[int]);",
            "Unsupported C parameter",
        ),
        (
            "#header(\"bad.h\") unsafe foreign fn bad():Ref[int];",
            "Unsupported C return",
        ),
        (
            "#header(\"../bad.h\") unsafe foreign fn bad();",
            "Invalid C header",
        ),
        (
            "#header(\"x.h\") #symbol(\"bad()\") unsafe foreign fn bad();",
            "Invalid C symbol",
        ),
    ] {
        p.fail(&format!("{decl} fn main(){{}}"), msg);
    }

    p.fail(
        r#"#header("string.h") unsafe foreign fn strlen(x:string):int32;
        fn main(){unsafe{strlen("x");}}"#,
        "C signature mismatch for strlen",
    );
    for (body, diagnostic) in [
        (
            "let mut v=\"x\";v.append(__local,0);byteCount(v);",
            "Embedded NUL",
        ),
        (
            "let p=Ref[int32]::of(__local,5);p.lock();check_pointer(p);",
            "read-only C reference",
        ),
        (
            "let p=Ref[int32]::of(__local,5);delete(p);check_pointer(p);",
            "Invalid or read-only",
        ),
    ] {
        p.source(&format!("{bindings} fn main(){{unsafe{{{body}}}}}"));
        success(p.build(&["--debug", "--sanitize", "-O3"]));
        let output = p.run();
        let stderr = String::from_utf8_lossy(&output.stderr);
        assert!(
            !output.status.success()
                && stderr.contains(diagnostic)
                && !stderr.contains("Sanitizer"),
            "{stderr}"
        );
    }
}

/// Installed C sources are part of the package lock. The importing project
/// must not need to repeat either the include paths or the linker inputs.
#[test]
#[ignore = "requires the Landmark SDK and a host C compiler"]
fn c_interop_packages() {
    let p = Project::new("foreign_packages");
    let dep = p.0.join("meter");
    let src = dep.join("src");
    let lib = p.0.join("packages");
    fs::create_dir_all(&src).unwrap();
    fs::write(
        dep.join("config.json"),
        r#"{"name":"meter","type":"library","version":"1.0.0","versionCode":1,
        "c":{"sources":["src/scale.c"],"includeDirs":["src"],"libraries":["m"]}}"#,
    )
    .unwrap();
    fs::write(
        src.join("scale.h"),
        "#include <stdint.h>\nint32_t scale(int32_t);\n",
    )
    .unwrap();
    fs::write(
        src.join("scale.c"),
        "#include \"scale.h\"\nint32_t scale(int32_t n){return 2*n;}\n",
    )
    .unwrap();
    fs::write(
        src.join("lib.lmk"),
        r#"#header("scale.h") unsafe foreign fn scale(n:int32):int32;
        export fn twice(n:int32):int32 {unsafe { return scale(n); }}"#,
    )
    .unwrap();
    let cmd = |args: &[&str]| {
        Command::new(env!("CARGO_BIN_EXE_lmc"))
            .current_dir(&p.0)
            .env("LMK_LIB", &lib)
            .args(args)
            .output()
            .unwrap()
    };
    // The generated adapter and C implementation are also included in a
    // native library output. Removed sources must leave no archive members.
    let build = || cmd(&["build", "--debug", &format!("--path={}", dep.display())]);
    success(build());
    let members = || {
        success(
            Command::new("ar")
                .arg("t")
                .arg(dep.join("build/debug/libmeter.a"))
                .output()
                .unwrap(),
        )
    };
    assert_eq!(members().matches("foreign_").count(), 2);
    p.source(r#"import "meter:lib" as m; fn main(){Console::printLine(m::twice(21) as string);}"#);
    success(cmd(&["get", "meter"]));
    success(cmd(&["build", "--debug", "--sanitize"]));
    assert_eq!(success(p.run()), "42\n");
    fs::write(lib.join("meter/1/src/scale.h"), "// changed\n").unwrap();
    assert!(!cmd(&["build", "--debug"]).status.success());
    fs::write(
        src.join("lib.lmk"),
        "export fn identity(v:int):int{return v;}",
    )
    .unwrap();
    fs::write(
        dep.join("config.json"),
        r#"{"name":"meter","type":"library"}"#,
    )
    .unwrap();
    success(build());
    assert!(!members().contains("foreign_"));
}

/// Compile a library against a physically minimal SDK to catch an accidental
/// dependency on the hosted prelude or on the implementation of the runtime.
#[test]
#[ignore = "requires the Landmark SDK and a host C compiler"]
fn independent_core() {
    fn copy_tree(source: &std::path::Path, destination: &std::path::Path) {
        fs::create_dir_all(destination).unwrap();
        for item in fs::read_dir(source).unwrap() {
            let item = item.unwrap();
            let path = destination.join(item.file_name());
            if item.path().is_dir() {
                copy_tree(&item.path(), &path);
            } else {
                fs::copy(item.path(), path).unwrap();
            }
        }
    }
    let p = Project::new("core");
    let sdk = p.0.join("sdk");
    let full = sdk_root();
    copy_tree(&full.join("runtime/include"), &sdk.join("runtime/include"));
    let core = fs::read_to_string(full.join("std/core.lmk")).unwrap();
    for module in core
        .lines()
        .filter_map(|line| line.strip_prefix("import \"std:")?.strip_suffix("\";"))
        .map(|m| format!("{m}.lmk"))
        .chain(["core.lmk".into(), "abi.version".into()])
    {
        let file = sdk.join("std").join(&module);
        fs::create_dir_all(file.parent().unwrap()).unwrap();
        fs::copy(full.join("std").join(module), file).unwrap();
    }
    fs::write(
        p.0.join("config.json"),
        r#"{"name":"probe","type":"library","prelude":"core"}"#,
    )
    .unwrap();
    let source = p.0.join("src/lib.lmk");
    fs::write(
        &source,
        r#"export fn identity(x:int):int{return x;}
        export fn first(view:Slice[int]):Option[int] {
            if view.size()==0 {return None;}
            return Some(view[0]);
        }"#,
    )
    .unwrap();
    let build = || {
        Command::new(env!("CARGO_BIN_EXE_lmc"))
            .current_dir(&p.0)
            .env("LMK_HOME", &sdk)
            .args(["build", "--debug"])
            .output()
            .unwrap()
    };
    success(build());
    assert!(p.0.join("build/debug/libprobe.a").is_file());
    assert!(!p.0.join("build/debug/native/liblmk_rt.a").exists());
    fs::write(&source, "export fn host(){Console::printLine(\"host\");}").unwrap();
    let result = build();
    assert!(
        !result.status.success() && String::from_utf8_lossy(&result.stderr).contains("Console")
    );
}

/// Run the layered SDK in a private working directory for file tests.
/// Verify that both staging and native lowering reject shared copies of owners.
#[test]
#[ignore = "requires the Landmark SDK, libuv and local sockets"]
fn standard_library_layers() {
    let p = Project::new("layers");
    p.source(include_str!("fixtures/layers.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.execute(Some(b""))), "9 tests passed\n");
        assert!(!p.0.join("buffer-test.tmp").exists());
    }
    let guard = "class Guard {} impl Droppable for Guard {fn drop(this){}}";
    for body in [
        "let values = [Guard {}];",
        "let values = Array[Option[Guard]]::ofSize(__local, 1);",
        "let owner = copy(__local, Guard {}); let duplicate = owner.deref();",
        "let mut items:List[Guard]; items.add(Guard {});",
    ] {
        p.fail(
            &format!("{guard} fn main(){{{body}}}"),
            "cannot copy Droppable",
        );
    }
    for body in [
        "let values = [Guard {}];",
        "let owner = copy(__local, Guard {}); let duplicate = owner.deref();",
    ] {
        p.fail(&format!("{guard} fn stage():int{{{body} return 0;}} fn main(){{let n = comptime(stage());}}"), "cannot copy Droppable");
    }
}

/// Build the public I/O examples directly from the SDK guide so the
/// documented task signatures and explicit contexts stay synchronized.
#[test]
#[ignore = "requires the Landmark SDK, libuv and local sockets"]
fn standard_library_examples() {
    let p = Project::new("sdk_examples");
    let guide = standard_library_guide();
    let example = |heading: &str| {
        guide
            .split_once(heading)
            .unwrap()
            .1
            .split_once("```landmark\n")
            .unwrap()
            .1
            .split_once("```")
            .unwrap()
            .0
    };
    p.source(example("## SIMD vectors"));
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    assert_eq!(success(p.run()), "12\n");
    p.source(example("## Timers and the event loop"));
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    assert_eq!(success(p.run()), "Advanced true, one-shot 1\n");
    p.source(example("### UTC instants"));
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    assert_eq!(success(p.run()), "123 microseconds\n");
    p.source(example("### OS threads and shared channels"));
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    assert_eq!(success(p.run()), "30\n");
    p.source(example("### Random streams"));
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    assert_eq!(success(p.run()), "Six dice total 18\n");
    p.source(example("### UUIDs"));
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    assert_eq!(
        success(p.run()),
        "Example 2ed6657d-e927-568b-95e1-2665a8aea6a2\n"
    );
    p.source(example("### TCP"));
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    assert_eq!(success(p.execute(Some(b""))), "x\n");
    fs::write(p.0.join("input.txt"), "text").unwrap();
    p.source(&format!(
        "{}\n{}\n{}",
        example("### Files"),
        example("## Failure, cancellation and ownership"),
        r#"fn main(){Console::printLine(inspect(__local, "input.txt"));}"#
    ));
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    assert_eq!(success(p.execute(Some(b""))), "text\n");
}

/// Verify real package discovery and execution without changing production
/// sources, generated C, or the library archive.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn package_test_discovery() {
    let p = Project::new("discovery");
    fs::write(
        p.0.join("config.json"),
        r#"{"name":"probe","type":"library"}"#,
    )
    .unwrap();
    fs::write(p.0.join("src/lib.lmk"), "fn twice(n:int):int{return n*2;}").unwrap();
    let run = |args: &[&str]| {
        Command::new(env!("CARGO_BIN_EXE_lmc"))
            .current_dir(p.0.join("src"))
            .arg("test")
            .args(args)
            .env("LMK_HOME", sdk_root())
            .output()
            .unwrap()
    };
    assert!(!run(&[]).status.success());
    let tests = p.0.join("tests");
    fs::create_dir_all(tests.join("other")).unwrap();
    fs::write(tests.join("other/config.json"), "{}").unwrap();
    fs::write(tests.join("other/skip.lmk"), "invalid").unwrap();
    let source = tests.join("numbers.lmk");
    fs::write(
        &source,
        r#"import "std:test";
        import "self:lib";
        // #test fn ignored() {}
        #test fn addition(){expect(twice(21)==42,"answer");}
        #test fn __lmkSuite(){await sleep(__local,0);}"#,
    )
    .unwrap();
    let manual = p.0.join("src/manual_test.lmk");
    fs::write(&manual, r#"fn main(){Console::printLine("manual");}"#).unwrap();
    assert_eq!(
        success(run(&["--list"])).replace('\\', "/"),
        "src/manual_test.lmk\ntests/numbers.lmk\n"
    );
    assert!(!p.0.join("build").exists());
    assert_eq!(success(run(&["--sanitize"])), "manual\n2 tests passed\n");
    assert!(!p.0.join("dist").exists() && !p.0.join("build/step").exists());
    fs::write(&manual, "#test unsafe fn invalid(){}").unwrap();
    fs::write(
        &source,
        r#"import "std:test";
        #test fn failed(){expect(false,"broken");}
        #test fn after(){Console::printLine("continued");}"#,
    )
    .unwrap();
    let output = run(&["--sanitize"]);
    let err = String::from_utf8_lossy(&output.stderr);
    assert!(
        !output.status.success() && err.contains("safe top-level") && err.contains("2 failed"),
        "{err}"
    );
    let out = String::from_utf8_lossy(&output.stdout);
    assert!(
        out.contains("FAIL failed") && out.contains("continued") && !out.contains("manual"),
        "{out}"
    );
    fs::write(&manual, "#test fn first(){} fn main(){}").unwrap();
    fs::write(&source, "#test fn input(n:int){}").unwrap();
    let output = run(&[]);
    let err = String::from_utf8_lossy(&output.stderr);
    assert!(
        !output.status.success() && err.contains("manual main") && err.contains("safe top-level"),
        "{err}"
    );
}

/// Exercise full pipes and cancellation against a local peer with no shell
/// or external services. The peer uses POSIX sleep.
#[cfg(unix)]
#[test]
#[ignore = "requires native SDK"]
fn standard_library_process() {
    let p = Project::new("process");
    success(
        Command::new("cc")
            .args(["tests/fixtures/process_child.c", "-o"])
            .arg(p.0.join("child"))
            .output()
            .unwrap(),
    );
    p.source(include_str!("fixtures/process.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        success(p.execute(Some(b"")));
    }
}

/// Check owned resources, path and number boundaries, cancellation and
/// wakeup ordering with the optimizer both disabled and enabled.
#[test]
#[ignore = "requires native SDK"]
fn standard_library_milestones() {
    let p = Project::new("milestones");
    p.source(include_str!("fixtures/milestones.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.execute(Some(b""))), "7 tests passed\n");
    }
    // A root wait has no Task result. A missing sender must still
    // fail before the runtime tries to retire the pinned entry arena.
    p.source(
        r#"import "std:async/channel";
        fn main(){let q=Channel[int]::new(__local,1); q.receive();}"#,
    );
    success(p.build(&["--debug", "--sanitize"]));
    let stalled = p.run();
    let err = String::from_utf8_lossy(&stalled.stderr);
    assert!(
        !stalled.status.success()
            && err.contains("unfinished Landmark tasks")
            && !err.contains("Sanitizer"),
        "{err}"
    );
}

/// Exercise the public command in an isolated directory. No SDK is needed
/// to scaffold a project, validate its manifest or reject conflicting flags.
#[test]
fn new_project_kinds() {
    let root = Project::new("new_packages");
    let new = |args: &[&str]| {
        Command::new(env!("CARGO_BIN_EXE_lmc"))
            .current_dir(&root.0)
            .arg("new")
            .args(args)
            .output()
            .unwrap()
    };
    for (dir, args, kind, entry) in [
        ("my_project", vec![], "app", "main"),
        ("hello", vec!["hello", "--app"], "app", "main"),
        (
            "nested/math",
            vec!["--lib", "nested/math"],
            "library",
            "lib",
        ),
        (
            "helpers",
            vec!["helpers", "--type=library"],
            "library",
            "lib",
        ),
        ("cli", vec!["--type", "app", "cli"], "app", "main"),
    ] {
        success(new(&args));
        let path = root.0.join(dir);
        let manifest =
            landmark_frontend::config::PackageManifest::read_from(path.to_str().unwrap()).unwrap();
        assert_eq!(manifest.r#type, kind);
        assert_eq!(manifest.name, path.file_name().unwrap().to_str().unwrap());
        assert_eq!(manifest.pretty_name, manifest.name);
        assert!(path.join(format!("src/{entry}.lmk")).is_file());
        assert_eq!(fs::read_dir(path.join("src")).unwrap().count(), 1);
        let ignore = fs::read_to_string(path.join(".gitignore")).unwrap();
        for rule in ["/build/", "/dist/", ".env", "!.env.example"] {
            assert!(
                ignore.lines().any(|line| line == rule),
                "{dir} lacks {rule}"
            );
        }
    }
    for args in [
        vec!["--app", "--lib", "bad"],
        vec!["--type", "plugin", "bad"],
        vec!["bad", "extra"],
        vec!["--unknown"],
        vec!["std"],
    ] {
        assert_eq!(new(&args).status.code(), Some(2));
    }
    assert!(!root.0.join("bad").exists());
    let existing = root.0.join("hello/.gitignore");
    fs::write(&existing, "custom-rule\n").unwrap();
    assert!(!new(&["--lib", "hello"]).status.success());
    assert_eq!(fs::read_to_string(existing).unwrap(), "custom-rule\n");
    assert!(!root.0.join("hello/src/lib.lmk").exists());
    assert!(success(new(&["--help"])).contains("--lib"));
}

/// Separate event loops must be able to share a port without moving sockets.
#[test]
#[cfg(unix)]
#[ignore = "requires the Landmark SDK, libuv and SO_REUSEPORT"]
fn reuse_port_listeners() {
    let p = Project::new("reuse_port");
    p.source(include_str!("fixtures/reuse_port.lmk"));
    for level in ["-O0", "-O3"] {
        // The HTTP/1-only entry must remain independent of libnghttp2.
        success(
            p.build_command(&["--debug", "--sanitize", level])
                .env("LMK_NGHTTP2", p.0.join("missing"))
                .output()
                .unwrap(),
        );
        assert_eq!(success(p.run()), "ok\n");
    }
}

/// Both number types are implemented with ordinary Landmark arrays and traits.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn arbitrary_precision_numbers() {
    let p = Project::new("big_numbers");
    p.source(include_str!("fixtures/big_numbers.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "ok\n");
    }
}

/// Verify entropy, encoding and key derivation under both optimizer levels.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn crypto_helpers() {
    let p = Project::new("crypto_helpers");
    p.source(include_str!("fixtures/crypto.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "ok\n");
    }
}

/// Exercise the UUID value type, UTC decoding, lazy random streams and
/// SHA-1 vectors with both the checked and optimized generated programs.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn uuid_and_random_streams() {
    let p = Project::new("uuid");
    p.source(include_str!("fixtures/uuid.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "ok\n");
    }
}

/// Check Landmark implementations against fixed interoperability vectors.
/// Exercise full-cost password records in the optimized build and the
/// smaller deterministic Argon2id vector in both builds.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn sodium_algorithms() {
    let p = Project::new("sodium_algorithms");
    p.source(include_str!("fixtures/sodium.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        let output = p.execute_with_limit(
            None,
            |cmd| {
                cmd.env("FULL_PASSWORD_TEST", if level == "-O3" { "1" } else { "0" });
            },
            180,
        );
        assert_eq!(success(output), "ok\n");
    }
}

/// Fixed vectors must work in the generated executable without a system
/// cryptography provider. These projects need only the standard SDK.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn crypto_interoperability() {
    for (name, source) in [
        (
            "crypto_vectors",
            include_str!("fixtures/crypto_vectors.lmk"),
        ),
        ("boxes", include_str!("fixtures/boxes.lmk")),
        ("crypto_bytes", include_str!("fixtures/crypto_bytes.lmk")),
        ("multipart", include_str!("fixtures/multipart.lmk")),
        ("edwards", include_str!("fixtures/edwards.lmk")),
        (
            "crypto_packets",
            include_str!("fixtures/crypto_packets.lmk"),
        ),
        ("secretstream", include_str!("fixtures/secretstream.lmk")),
        ("passwords", include_str!("fixtures/passwords.lmk")),
        ("aegis", include_str!("fixtures/aegis.lmk")),
        ("ipcrypt", include_str!("fixtures/ipcrypt.lmk")),
        ("ristretto", include_str!("fixtures/ristretto.lmk")),
        ("kem", include_str!("fixtures/kem.lmk")),
        ("mldsa", include_str!("fixtures/mldsa.lmk")),
    ] {
        let p = Project::new(name);
        p.source(source);
        for level in ["-O0", "-O3"] {
            success(p.build(&["--debug", "--sanitize", level]));
            assert_eq!(success(p.run()), "ok\n");
        }
    }
}

/// Constructing all seven XMSS layers requires over two million SHA-256
/// compressions. Run the complete deterministic signature at -O3.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn slh_dsa_signature() {
    let p = Project::new("slhdsa");
    p.source(include_str!("fixtures/slhdsa.lmk"));
    success(p.build(&["--debug", "--sanitize", "-O3"]));
    assert_eq!(success(p.execute_with_limit(None, |_| {}, 180)), "ok\n");
}

/// Exercise complete and partial input blocks for the symmetric primitives.
/// The debug build evaluates every AES operation with sanitizer checks.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn crypto_block_boundaries() {
    let p = Project::new("crypto_boundaries");
    p.source(include_str!("fixtures/crypto_boundaries.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.execute_with_limit(None, |_| {}, 90)), "ok\n");
    }
}

/// Compile the documented crypto programs verbatim. They use only the SDK
/// and the OS entropy source, including the examples with fresh private keys.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn documented_crypto_examples() {
    let guide = standard_library_guide();
    let p = Project::new("crypto_examples");
    for (heading, expected) in [
        ("Authenticated messages", "paid"),
        (
            "Hashing a message in parts",
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        ),
        ("Encapsulating a shared key", "Shared keys match"),
        ("Signing with a context", "Verified"),
        ("Public-key boxes", "hello"),
        ("Ordered encrypted streams", "done"),
    ] {
        let section = guide.split_once(&format!("\n### {heading}\n")).unwrap().1;
        let source = section
            .split_once("```landmark\n")
            .unwrap()
            .1
            .split_once("```")
            .unwrap()
            .0;
        p.source(source);
        success(p.build(&["--debug", "--sanitize", "-O3"]));
        assert_eq!(success(p.run()).trim_end(), expected, "{heading}");
    }
}

/// Compile real target instructions and reject invalid Landmark operands
/// before invoking the assembler. An inactive template must never reach CC.
#[test]
#[ignore = "requires the Landmark SDK and a host C compiler"]
fn target_and_assembly() {
    let p = Project::new("asm");
    p.source(
        r#"
        comptime fn nativeArm(): boolean {return Target::arch()=="aarch64";}
        unsafe fn increment(n:int):int {
            let mut value=n;
            if comptime(nativeArm()) {
                asm volatile("add %[v], %[v], %1" : [v] "+r"(value) : "r"(2) : "cc");
            } else {
                if comptime(Target::arch()=="x86_64") {
                    asm("addq %1, %0" : "+r"(value) : "r"(2) : "cc");
                } else {
                    value+=2;
                }
            }
            return value;
        }
        fn main(){
            unsafe {
                asm("");
                asm("" ::: "memory");
                if comptime(Target::freestanding()) {asm("invalid_host_instruction");}
                if increment(40)!=42 {panic("assembly result");}
            }
            Console::printLine(Target::os());
            Console::printLine(Target::arch());
        }
    "#,
    );
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(
            success(p.run()),
            format!("{}\n{}\n", std::env::consts::OS, std::env::consts::ARCH)
        );
    }
    for (src, expected) in [
        (r#"fn main(){asm("nop");}"#, "requires an unsafe"),
        (
            r#"fn main(){unsafe {let x=1;asm("" : "=r"(x));}}"#,
            "writable runtime storage",
        ),
        (
            r#"fn main(){unsafe {asm("" : "=r"(2));}}"#,
            "writable runtime storage",
        ),
        (
            r#"fn main(){unsafe {asm("" :: "r"("text"));}}"#,
            "scalar or pointer",
        ),
        (
            r#"fn main(){unsafe {asm("" : "r"(x));}}"#,
            "output constraints",
        ),
        (
            r#"fn main(){unsafe {asm("" :: [x] "r"(1), [x] "r"(2));}}"#,
            "unique ASCII",
        ),
        (r#"fn main(){comptime {asm("nop");}}"#, "runtime-only"),
        (
            r#"fn main(){unsafe {let x="nop";asm(x);}}"#,
            "template string",
        ),
        (
            r#"fn main(){unsafe {asm("bad\0template");}}"#,
            "cannot contain NUL",
        ),
    ] {
        p.fail(src, expected);
    }
}

/// Provide both libraries under one basename. Only the selected variant
/// exports each symbol. The loader must find the shared object without a
/// process-wide library path, even when its directory contains spaces.
#[cfg(any(target_os = "macos", target_os = "linux"))]
#[test]
#[ignore = "requires cc, ar, the Landmark SDK and libuv"]
fn targeted_libraries() {
    let p = Project::new("linkage");
    let dir = p.0.join("native files");
    fs::create_dir_all(&dir).unwrap();
    fs::write(
        dir.join("probe.h"),
        "#include <stdint.h>\nint32_t fixed(void);\nint32_t shared(void);\n",
    )
    .unwrap();
    for (file, body) in [("fixed", "return 40;"), ("shared", "return 2;")] {
        fs::write(
            dir.join(format!("{file}.c")),
            format!("#include \"probe.h\"\nint32_t {file}(void){{{body}}}\n"),
        )
        .unwrap();
    }
    let run = |exe: &str, args: &[&str]| {
        success(
            Command::new(exe)
                .current_dir(&dir)
                .args(args)
                .output()
                .unwrap(),
        );
    };
    run("cc", &["-c", "fixed.c", "-o", "fixed.o"]);
    run("ar", &["rcs", "libanswer.a", "fixed.o"]);
    let dylib = if cfg!(target_os = "macos") {
        run(
            "cc",
            &[
                "-dynamiclib",
                "-Wl,-install_name,@rpath/libanswer.dylib",
                "shared.c",
                "-o",
                "libanswer.dylib",
            ],
        );
        "libanswer.dylib"
    } else {
        run(
            "cc",
            &[
                "-shared",
                "-fPIC",
                "-Wl,-soname,libanswer.so",
                "shared.c",
                "-o",
                "libanswer.so",
            ],
        );
        "libanswer.so"
    };
    let source = r#"
        #header("probe.h") unsafe foreign fn fixed(): int32;
        #header("probe.h") unsafe foreign fn shared(): int32;
        fn main(){unsafe {if fixed()!=40 || shared()!=2 {panic("linkage");}}}
    "#;
    p.source(source);
    let mut config = serde_json::json!({
        "name":"probe","type":"app",
        "c":{"includeDirs":["native files"],"libraryDirs":["native files"],"libraries":["m"]},
        "targets":[
            {"os":"missing","dependencies":[{"name":"absent","versionCode":1}],"c":{"sources":["missing.c"]}},
            {"os":std::env::consts::OS,"arch":std::env::consts::ARCH,"freestanding":false,
            "c":{"libraries":[{"kind":"static","name":"answer"},{"kind":"dynamic","path":dir.join(dylib)}]}}
        ]
    });
    let write =
        |data: &serde_json::Value| fs::write(p.0.join("config.json"), data.to_string()).unwrap();
    write(&config);
    success(
        Command::new(env!("CARGO_BIN_EXE_lmc"))
            .arg("get")
            .current_dir(&p.0)
            .output()
            .unwrap(),
    );
    for paths in [true, false] {
        if !paths {
            config["targets"][1]["c"]["libraries"] = serde_json::json!([
                {"kind":"static","path":"native files/libanswer.a"},{"kind":"dynamic","name":"answer"}
            ]);
        }
        write(&config);
        success(p.build(&["--debug", "--sanitize", "-O3"]));
        success(p.run());
    }
    config["targets"][1]["c"]["libraries"][0]["kind"] = serde_json::json!("dynamic");
    write(&config);
    p.fail(source, "Expected a Dynamic C library");
    config["targets"][1]["c"]["libraries"][0] = serde_json::json!({"kind":"static","name":"-flag"});
    write(&config);
    p.fail(source, "Invalid C library name");
    config["targets"][1]["c"]["libraries"][0] =
        serde_json::json!({"kind":"static","name":"answer","path":"libanswer.a"});
    write(&config);
    p.fail(source, "exactly one of name or path");

    // Remove only the archive. A same-named shared library is still present.
    fs::remove_file(dir.join("libanswer.a")).unwrap();
    config["targets"][1]["c"]["libraries"][0] =
        serde_json::json!({"kind":"static","name":"answer"});
    write(&config);
    p.fail(source, "Cannot find libanswer.a");
}

/// Installation, transitive selection, lock verification, and removal must all
/// agree on the target even when two platforms declare the same package name.
#[test]
fn conditional_dependency_commands() {
    let p = Project::new("target_deps");
    let lib = p.0.join("packages");
    let dep = p.0.join("platform");
    fs::create_dir_all(dep.join("src")).unwrap();
    fs::write(dep.join("config.json"),r#"{"name":"platform","type":"library","versionCode":2,"version":"1.0.0",
        "targets":[{"freestanding":false,"dependencies":[{"name":"uninstalled","versionCode":3}]}]}"#).unwrap();
    let config = p.0.join("config.json");
    let original = serde_json::json!({"name":"probe","type":"app","targets":[
        {"freestanding":false,"dependencies":[{"name":"platform","versionCode":1}]},
        {"os":"linux","arch":"aarch64","freestanding":true,"dependencies":[{"name":"platform","versionCode":2}]}
    ]});
    fs::write(&config, original.to_string()).unwrap();
    let cli = |verb: &str| {
        success(
            Command::new(env!("CARGO_BIN_EXE_lmc"))
                .current_dir(&p.0)
                .env("LMK_LIB", &lib)
                .args([verb, "--freestanding=aarch64-linux", "platform"])
                .output()
                .unwrap(),
        );
    };
    cli("get");
    assert_eq!(fs::read_to_string(&config).unwrap(), original.to_string());
    let lock = fs::read_to_string(p.0.join("lmk.lock")).unwrap();
    assert!(lock.contains("platform") && !lock.contains("uninstalled"));
    cli("remove");
    let result: serde_json::Value = serde_json::from_slice(&fs::read(config).unwrap()).unwrap();
    assert_eq!(result["targets"][0], original["targets"][0]);
    assert_eq!(result["targets"][1]["dependencies"], serde_json::json!([]));
}

/// A fallback binds the complete enum, evaluates the subject once, and never
/// hides a misspelled constructor. Exercise the interpreter and C backend.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn self_and_match_coverage() {
    let p = Project::new("patterns");
    p.source(
        r#"
    class Holder[type T] {
        public data:T;
        public fn of(x:T):Self {return Self {data:x};}
        public fn again(this):Self {return Self::of(this.data);}
    }
    enum State {
        Ready(int), Waiting, Done,
        fn code(this):int {return match this {Self::Ready(n)=>n, _=>10,};}
        fn initial():Self {return Self::Waiting;}
    }
    let mut calls = 0;
    fn nextState():State {calls+=1;return State::initial();}
    fn main(){
        let a=match nextState() {Ready(n)=>n, other=>other.code(),};
        let b=comptime(match State::Done {Ready(n)=>n, rest=>rest.code(),});
        let opt=Option[int]::Some(42);
        let c=match opt {None=>0, some=>some.unwrap(),};
        let d=Holder[int]::of(c).again().data;
        let staged=comptime(Holder[int]::of(42).again().data);
        if staged!=42 || calls!=1 || a!=10 || b!=10 || d!=42 {panic("bad match");}
    }
    "#,
    );
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        success(p.run());
    }
    for (arms, error) in [
        ("Some(x)=>x,", "Missing variants: None"),
        ("Smoe(x)=>x, _=>0,", "Unknown pattern"),
        ("Some(1)=>1, _=>0,", "payload name"),
        ("Some(x)=>x, Some(y)=>y, _=>0,", "Duplicate pattern"),
        ("_=>0, None=>1,", "Unreachable match arm"),
        ("rest=>0, Some(y)=>y,", "Unreachable match arm"),
        ("None=>0,Some(x)=>x,_=>1,", "Unreachable catch-all"),
        ("Other::None=>1, _=>2,", "different enum"),
    ] {
        for stage in ["", "comptime"] {
            p.fail(&format!("enum Other{{None}} fn main(){{let y={stage}(match Option[int]::None {{{arms}}});}}"),error);
        }
    }
    p.fail(
        "fn unused[type T](x:Option[T]):int {return match x {None=>1,};} fn main(){}",
        "Missing variants: Some",
    );
    p.fail("enum Mode[type T] {Off, On(T), fn check(this):int{return match this {Off=>0,};}} fn main(){}", "Missing variants: On");
    p.fail("class Unused { public fn get(this, x:Option[int]):int {return match x {None=>1,};}} fn main(){}", "Missing variants: Some");
    p.fail(
        "fn main(){let x:Option[int]=None;let y=match x {other=>other.isSome(),};other.isNone();}",
        "Unknown identifier",
    );
}

/// Compile the shared binary fixture at both optimization levels, then
/// run an independent format oracle against its byte streams.
fn check_compression_oracle(name: &str, script: &str) {
    let p = Project::new(name);
    p.source(include_str!("fixtures/compression.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(
            success(
                Command::new("python3")
                    .arg("-B")
                    .arg(
                        PathBuf::from(env!("CARGO_MANIFEST_DIR"))
                            .join("tests")
                            .join(script)
                    )
                    .arg(p.0.join("build/debug/probe"))
                    .current_dir(&p.0)
                    .output()
                    .unwrap()
            ),
            "ok\n"
        );
    }
}

/// Independent DEFLATE, zlib and gzip checks, including malformed streams.
#[test]
#[ignore = "requires the Landmark SDK, libuv and Python 3"]
fn compression_interop() {
    check_compression_oracle("compression", "compression_oracle.py");
}

/// Exercise both directions of the Zstandard wire format without linking
/// the command-line reference codec into any Landmark program.
#[test]
#[ignore = "requires the Landmark SDK, libuv, Python 3 and the zstd CLI"]
fn zstd_interop() {
    check_compression_oracle("zstd", "zstd.py");
}

/// Callback shapes must survive both native optimization and interpretation.
/// Test valid programs and the diagnostic boundary for genuinely unknown slots.
#[test]
#[ignore = "requires the Landmark SDK and libuv"]
fn contextual_callback_inference() {
    let p = Project::new("inference");
    p.source(include_str!("fixtures/inference.lmk"));
    for level in ["-O0", "-O3"] {
        success(p.build(&["--debug", "--sanitize", level]));
        assert_eq!(success(p.run()), "12\n6\n");
    }
    for (source, message) in [
        (
            "fn main(){let unknown=fn(x)=>x;}",
            "Cannot infer type of callback parameter",
        ),
        (
            "fn main(){let bad:fn(int)=>int=fn(x)=>true;}",
            "Expected int",
        ),
        (
            "fn main(){let bad:fn(int)=>int=fn(x,y)=>x;}",
            "callback parameters",
        ),
        (
            "fn main(){let f=fn(b:boolean){if b{return 1;} return true;};}",
            "Conflicting callback returns",
        ),
        (
            "fn main(){let f=fn(b:boolean){if b{return 1;}};}",
            "Missing return",
        ),
        (
            "fn main(){let f:fn(int)=>int=fn(x){x=3;return x;};}",
            "mutable location",
        ),
        (
            "fn same[type T](x:T,y:T):T{return x;} fn main(){let a=same(1,false);}",
            "Conflicting types",
        ),
    ] {
        p.fail(source, message);
    }
}

/// Only descriptors with an explicit deep-copy adapter may enter a shared region.
/// Validate nested fields even if the value never reaches Thread::start.
#[test]
#[ignore = "requires the Landmark SDK"]
fn shared_snapshot_boundaries() {
    let p = Project::new("shared-boundaries");
    for value in [
        "SharedRef[Ref[int]]::new(__local, copy(__local, 1))",
        "SharedRef[Bad]::new(__local, Bad { link: copy(__local, 1) })",
        "SharedRef[Array[string]]::new(__local, [\"a\"])",
        "SharedRef[AtomicInt]::new(__local, AtomicInt::new(__local, 1))",
        "SharedRef[tuple(int, string)]::new(__local, tuple(2, \"test\"))",
    ] {
        p.fail(
            &format!("class Bad {{ public link: Ref[int]; }} fn main() {{ let bad = {value}; }}"),
            "pointer-free",
        );
    }
    p.fail(
        "fn main(){let s = SharedRef[string]::new(__local, \"x\"); let value = s.deref();}",
        "deref(ctx)",
    );
    p.fail(
        "fn make(): SharedRef[int] {return SharedRef[int]::new(__local, 1);}
         fn main(){let work = Thread::start(__local, make);}",
        "cannot transfer SharedRef[int] as output",
    );
}

/// A shared guard cannot replace the protected value. Neither loop-owned
/// lock may be transferred to an independent scheduler.
#[test]
#[ignore = "requires the Landmark SDK"]
fn guard_access_boundaries() {
    let p = Project::new("guard-access");
    p.fail(
        r#"import "std:async/sync";
        fn main(){let lock=RwLock[int]::new(__local, 1); lock.read().set(2);}"#,
        "RwLockReadGuard[int]::set",
    );
    for lock in ["Mutex", "RwLock"] {
        p.fail(
            &format!(
                r#"import "std:async/sync";
                fn take(value: {lock}[int]) {{}}
                fn main(){{let t=Thread::start(__local, take, {lock}[int]::new(__local, 1));}}"#
            ),
            "cannot transfer",
        );
    }
}

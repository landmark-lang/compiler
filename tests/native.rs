//! Run with the SDK checkout (compiler, runtime, std and lib siblings):
//! cargo test --test native -- --ignored
use std::{
    fs,
    path::PathBuf,
    process::{Command, Output},
};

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
    fn build(&self, flags: &[&str]) -> Output {
        Command::new(env!("CARGO_BIN_EXE_lmc"))
            .arg("build")
            .arg(format!("--path={}", self.0.display()))
            .args(flags)
            .output()
            .unwrap()
    }
    fn run(&self) -> Output {
        self.execute(None)
    }
    /// Lost wakeups and missing loop checkpoints must fail the fixture
    /// instead of blocking every subsequent native test indefinitely.
    fn execute(&self, input: Option<&[u8]>) -> Output {
        use std::io::Write;
        use std::process::Stdio;
        use std::time::{Duration, Instant};
        let mut command = Command::new(self.0.join("build/debug/probe"));
        if input.is_some() {
            command.current_dir(&self.0).stdin(Stdio::piped());
        }
        let mut child = command
            .env("LMK_ARENA_SIZE", "1024")
            .stdout(Stdio::piped())
            .stderr(Stdio::piped())
            .spawn()
            .unwrap();
        if let Some(bytes) = input {
            child.stdin.take().unwrap().write_all(bytes).unwrap();
        }
        let deadline = Instant::now() + Duration::from_secs(15);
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
        child.wait_with_output().unwrap()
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
            "let p=Ref::of(4);p.lock();p.set(5);",
            "Invalid reference write",
        ),
        (
            "let p=Ref::of(4);delete(p);p.set(1);",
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
    fs::copy("test/config.json", p.0.join("config.json")).unwrap();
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
            "fn main(){let x=Ref[int]::of(2);let y:int=x.deref();}",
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
            "fn main(){let x=Ref[int]::of(5);let y:Ref[string]=x;}",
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
    let include = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../runtime/include");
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
    m.dependencies[0].version_code = 9;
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
                && c.contains("lm_task_should_cancel(")
        );
        assert!(!c.contains("uv_run("));
    }
    for (body, msg) in [
        ("let t:Task[int]; await t;", "unassigned task"),
        ("await sleep(-1);", "Negative sleep"),
        ("let slot=new[Task[int]](); let t=spawn(fn():int{ let me=slot.deref().unwrap(); return await me; });slot.set(t); await t;", "Cyclic task wait"),
        ("let f:fn(); spawn(f);","Unassigned task callback"),
    ] {
        p.source(&format!("fn main(){{{body}}}"));
        success(p.build(&["--debug","--sanitize","-O3"]));
        let result=p.run();
        let err=String::from_utf8_lossy(&result.stderr);
        assert!(!result.status.success() && err.contains(msg) && !err.contains("Sanitizer"),"{err}");
    }
    p.fail("fn main(){ await 42; }", "await expects Task");
    p.fail("fn main(){let x=comptime(await sleep(0));}", "Cannot await");
    p.fail("fn main(){let x:int=sleep(0);}", "Expected int");
    p.fail(
        "fn main(){let x=spawn(fn(n:int):int{return n;});}",
        "No compatible",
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
    }
    for (src,msg) in [
        ("fn main(){let p=comptime(Ref[int]::of(3));}", "cannot escape"),
        ("fn main(){let x=comptime(tuple(1,new[int]()));}", "cannot escape"),
        ("comptime {let x=1;let r=ref x;r.set(2);} fn main(){}", "reference write"),
        ("comptime {let r=copy(5);delete(r);r.set(2);} fn main(){}", "Invalid compile-time reference"),
        ("comptime {let mut n:byte=255; n+=1;} fn main(){}", "overflow"),
        ("comptime {let mut n:uint128=340282366920938463463374607431768211455; n+=1;} fn main(){}", "overflow"),
        ("fn repeat[type T](x:T,y:T):T{return x;} fn main(){let a=repeat(1,true);}","Conflicting types"),
        ("type One[type T]=Option[T]; fn main(){let x:One;}","expects 1 type"),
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

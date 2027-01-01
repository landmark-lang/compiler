//! Exercise the same source graph with a sibling, an installed dependency and
//! SDK modules. No native toolchain or changes to the installed SDK are needed.
use landmark_frontend::{ast::AstArena, config::PackageManifest, emitter, parser::Parser};
use std::{fs, path::Path};

const PRIVATE: &str = r#"
    __library__ class Key { public value: int; }
    fn makeKey(): Key { return Key{value: 1}; }
    __library__ type Code = int;
    __library__ let marker = 7;
    __library__ fn secret(): int {return 42;}
    internal fn localOnly(): int {return 2;}
    class Vault {
        __library__ public value: int;
        __library__ public fn read(this): int {return this.value;}
        public fn make(): Self {return Self{value: secret()};}
    }
    __library__ impl Vault { public fn extra(this): int {return this.value;} }
    enum Entry { Open, __library__ Hidden }
"#;

/// Supply the fixture in one tree at a time so no unrelated declarations
/// can accidentally satisfy a lookup through an unqualified import.
fn check(origin: &str, body: &str) -> Result<(), String> {
    check_source(origin, &format!("fn main() {{ {body} }}"))
}

fn check_source(origin: &str, source: &str) -> Result<(), String> {
    // Parallel cases can observe the same timestamp on coarse host clocks.
    static NEXT: std::sync::atomic::AtomicUsize = std::sync::atomic::AtomicUsize::new(0);
    let serial = NEXT.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
    let nonce = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .unwrap()
        .as_nanos();
    let dir =
        std::env::temp_dir().join(format!("lmk_scope_{}_{nonce}_{serial}", std::process::id()));
    fs::create_dir(&dir).unwrap();
    let dep = dir.join("lib/store/7");
    fs::create_dir_all(dep.join("src")).unwrap();
    fs::write(
        dep.join("config.json"),
        r#"{"name":"store","version":"1.0.0","versionCode":7}"#,
    )
    .unwrap();
    let manifest: PackageManifest =
        serde_json::from_str(r#"{"name":"app","dependencies":[{"name":"store","versionCode":7}]}"#)
            .unwrap();
    let mut parser = Parser::new(dir.to_string_lossy(), manifest);
    let main = format!(r#"import "{origin}:vault" as v; import "{origin}:api"; {source}"#);
    let api = r#"import "self:vault" as inner;
        fn exposed(): int {
            let k: inner::Key = Key{value: inner::secret()};
            let n: inner::Code = inner::marker;
            let item = Vault::make();
            return item.read() + item.extra() + k.value + n;
        }"#
    .to_owned();
    parser.use_sources(
        move |path| match Path::new(path).file_name().unwrap().to_str().unwrap() {
            "main.lmk" => Ok(main.clone()),
            "vault.lmk" => Ok(PRIVATE.into()),
            "api.lmk" => Ok(api.clone()),
            // The fixture needs only int. Keep its reserved namespace and
            // the real prelude import path without loading an external SDK.
            "std.lmk" => Ok(r#"import "std:lmk/core";"#.into()),
            "core.lmk" => Ok("final class int;".into()),
            _ => Err(format!("Unexpected visibility fixture import {path}")),
        },
    );
    let mut a = AstArena::new();
    let root = parser
        .parse_file(
            &mut a,
            dir.join("src/main.lmk").to_str().unwrap(),
            true,
            "app::main",
        )
        .unwrap();
    fs::remove_dir_all(dir).unwrap();
    if let Some(d) = parser.diagnostics.iter().find(|d| d.is_error()) {
        return Err(d.message.clone());
    }
    emitter::check(
        &mut a,
        &parser.namespaces,
        root,
        true,
        &mut Default::default(),
    )
}

#[test]
fn library_boundaries() {
    for origin in ["self", "store", "std"] {
        check(origin, "let item = Vault::make(); let answer = exposed();").unwrap();
        for body in [
            "let x = v::secret();",
            "let x = comptime(secret());",
            "let x = v::marker;",
            "let x: v::Key;",
            "let x = makeKey().value;",
            "let x: v::Code;",
            "let x = Vault::make().value;",
            "let x = Vault::make().read();",
            "let x = Vault::make().extra();",
            "let x = Vault{value: 1};",
            "let x = Entry::Hidden;",
        ] {
            let result = check(origin, body);
            if origin == "self" {
                assert!(result.is_ok(), "{body} {result:?}");
            } else {
                let err = result.expect_err(body);
                assert!(err.contains("__library__"), "{origin} {body} {err}");
            }
        }
        assert!(check(origin, "let x = v::localOnly();")
            .unwrap_err()
            .contains("internal"));
    }
}

#[test]
fn conflicting_visibility_is_rejected() {
    for (declaration, message) in [
        ("internal __library__ fn f() {}", "namespace-level"),
        ("__library__ __library__ class C {}", "namespace-level"),
        ("__library__ export fn f() {}", "cannot be exported"),
        ("base Read {public fn get(this):int;} class C {} impl Read for C { __library__ fn get(this):int{return 1;} }", "reduces visibility"),
    ] {
        let err = check_source("std", &format!("{declaration} fn main() {{}}")).unwrap_err();
        assert!(err.contains(message), "{err}");
    }
}

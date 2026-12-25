//! Typed lowering into one translation unit and its public declarations.
mod calls;
mod enums;
mod expression;
mod function;
mod reflection;
mod types;
use crate::{
    ast::*,
    optimizer::{self, Constant},
    resolver::symbols::{attr, Symbols},
};
use std::collections::{BTreeMap, HashMap, HashSet};
use types::*;
type Res<T> = Result<T, String>;
/// One package's C declarations and definitions. The build driver writes the
/// header first and supplies its include directive when writing the body.
pub struct Program {
    pub header: String,
    pub body: String,
}

/// A typed expression in the generated translation unit.
///
/// A place has an address. Only a writable place accepts assignment or a
/// mutable receiver. Keep these properties separate so an immutable binding
/// can still be borrowed. A known constant can also have runtime storage.
#[derive(Clone, Debug)]
struct Value {
    ty: Ty,
    code: String,
    place: bool,
    writable: bool,
    constant: Option<Constant>,
}
impl Value {
    fn new(ty: Ty, code: impl Into<String>) -> Self {
        Self {
            ty,
            code: code.into(),
            place: false,
            writable: false,
            constant: None,
        }
    }
    fn place(mut self, writable: bool) -> Self {
        self.place = true;
        self.writable = writable;
        self
    }
}
/// Lexical state for one path through a function. Branches inherit bindings
/// and deferred expressions. Only selected compile-time branches may commit
/// changes to outer compiler storage.
#[derive(Clone, Default)]
struct Scope {
    vars: BTreeMap<String, Value>,
    sub: Sub,
    result: Ty,
    loops: usize,
    deferred: Vec<(usize, String)>,
    in_cleanup: bool,
    ns: NodeId,
    comptime: HashSet<String>,
    runtime_branch: bool,
}
/// State shared by all specializations in a package.
///
/// Collect forwards, layouts, prototypes and bodies separately. Discovering
/// a new type while lowering a body must put its declaration before the body.
/// The type codes also identify allocations during erased reference recovery.
struct Generator<'a> {
    a: &'a AstArena,
    symbols: Symbols,
    codes: BTreeMap<Ty, usize>,
    definitions: String,
    forwards: String,
    prototypes: String,
    body: String,
    seen: HashSet<String>,
    globals: BTreeMap<(NodeId, String), Value>,
    specializations: HashMap<(NodeId, String), usize>,
    level: u8,
}
/// Encode source bytes as one C string literal. Fixed-width octal escapes
/// keep following digits unambiguous and preserve embedded zero bytes.
fn quote(s: &str) -> String {
    format!(
        "\"{}\"",
        s.bytes()
            .map(|b| match b {
                32..=126 if !matches!(b, b'\\' | b'"' | b'?') => (b as char).to_string(),
                _ => format!("\\{b:03o}"),
            })
            .collect::<String>()
    )
}
/// Pass the UTF-8 byte count separately so embedded zeroes survive the ABI.
fn text(s: &str) -> String {
    format!("lm_text({}, {})", quote(s), s.len())
}
fn error(n: &AstNode, msg: impl std::fmt::Display) -> String {
    format!("{}:{}:{}: {msg}", n.source, n.line, n.column)
}

/// Lower the complete import graph to a native application or library.
///
/// `root` identifies the requested entry namespace. The namespace list is
/// in dependency order, so using its first entry can select a standard module.
/// Index declarations before rewriting expressions. Generate metadata only
/// after specialization has discovered all reachable concrete types.
///
/// # Errors
///
/// Reject invalid declarations, incompatible calls and missing application
/// entry points before handing the translation unit to the native compiler.
pub fn emit(
    a: &mut AstArena,
    namespaces: &[NodeId],
    root: NodeId,
    app: bool,
    level: u8,
) -> Res<Program> {
    let symbols = Symbols::resolve(a, namespaces)?;
    optimizer::optimize(a, level);
    let mut g = Generator {
        a,
        symbols,
        codes: BTreeMap::new(),
        definitions: String::new(),
        forwards: String::new(),
        prototypes: String::new(),
        body: String::new(),
        seen: HashSet::new(),
        globals: BTreeMap::new(),
        specializations: HashMap::new(),
        level,
    };
    let mut init = String::new();
    let mut scope = Scope::default();
    for id in g.symbols.globals.clone() {
        let n = g.node(id);
        scope.ns = n.context.unwrap();
        scope.vars = g.module_vars(scope.ns);
        g.local(&mut scope, id, &mut init)?;
        if g.globals
            .insert((scope.ns, n.id.clone()), scope.vars[&n.id].clone())
            .is_some()
        {
            return Err(error(n, "Duplicate global binding"));
        }
    }
    for &id in &g.symbols.checks {
        scope.ns = g.node(id).context.unwrap_or(root);
        scope.vars = g.module_vars(scope.ns);
        g.compile_block(&mut scope, id)?;
    }
    let mut main = None;
    let mut panic = None;
    let mut exit = None;
    let (roots, check_only) = optimizer::declaration_plan(a, root, app, level);
    for id in roots {
        let n = g.node(id);
        let func = g.specialize(id, Sub::new(), None, &BTreeMap::new())?;
        match n.id.as_str() {
            "main" if app => {
                if main.is_some()
                    || !func.result.is("void")
                    || !(func.params.is_empty() || func.params == [Ty::simple("Environment")])
                {
                    return Err(error(
                        n,
                        "Expected one fn main() or fn main(env: mut Environment)",
                    ));
                }
                main = Some(format!(
                    "{}({});",
                    func.name,
                    if func.params.is_empty() { "" } else { "*env" }
                ));
            }
            "onPanic" if app => {
                if func.params != [Ty::simple("Error")] || !func.result.is("boolean") {
                    return Err(error(n, "Expected fn onPanic(err: Error): boolean"));
                }
                panic=Some(format!("va_list ap; va_start(ap, ctx); (void)va_arg(ap,lmk_Thread*); lmk_LandmarkError *e=va_arg(ap,lmk_LandmarkError*); va_end(ap); (void){}(({} ){{.f_rawMessage=e->message,.f_rawStackTrace=e->reason,.f_rawCode=e->code}});",func.name,func.params[0].c()));
            }
            "onExit" if app => {
                if func.params.len() != 1 || !func.params[0].integer() {
                    return Err(error(n, "Expected onExit with an integer exit code"));
                }
                exit=Some(format!("va_list ap; va_start(ap, ctx); (void)va_arg(ap,lmk_Thread*); intptr_t code=(intptr_t)va_arg(ap,void*); va_end(ap); {}(code);",func.name));
            }
            _ => (),
        }
    }
    if app {
        let main = main.ok_or("Application has no main function")?;
        g.body+=&format!("void *lmk$onPanic(void *receiver,lmk_Context ctx,...) {{ (void)receiver; (void)ctx; {} return NULL; }}\nvoid *lmk$onExit(void *receiver,lmk_Context ctx,...) {{ (void)receiver; (void)ctx; {} return NULL; }}\n",panic.unwrap_or_default(),exit.unwrap_or_default());
        g.body += "void lmk_main(lmk_Environment *env) {\n(void)env;\n";
        let metadata = g.reflection()?;
        g.body += &metadata;
        g.body += &format!("{init}{main}\n}}\n");
    } else {
        let name = g
            .node(root)
            .id
            .split("::")
            .next()
            .unwrap()
            .replace('-', "_");
        g.prototypes += &format!("void lm_init_{name}(void);\n");
        g.body += &format!("void lm_init_{name}(void){{{init}}}\n");
    }
    let program = Program {
        header: format!(
            "#pragma once\n#include <lmk/values.h>\n{}{}{}",
            g.forwards, g.definitions, g.prototypes
        ),
        body: std::mem::take(&mut g.body),
    };
    // Freeze the artifact before validating unused concrete declarations.
    // Already reached specializations short-circuit through the symbol set.
    for id in check_only {
        g.specialize(id, Sub::new(), None, &BTreeMap::new())?;
    }
    Ok(program)
}
impl<'a> Generator<'a> {
    /// Give local globals priority and omit ambiguous imported names. A
    /// qualified lookup reads the original module slot directly.
    fn module_vars(&self, ns: NodeId) -> BTreeMap<String, Value> {
        let mut vars = BTreeMap::new();
        let mut seen = HashSet::new();
        if let Some(module) = self.node(ns).as_namespace() {
            for ((owner, name), value) in &self.globals {
                if module.imports.contains(owner) {
                    if seen.insert(name) {
                        vars.insert(name.clone(), value.clone());
                    } else {
                        vars.remove(name);
                    }
                }
            }
        }
        for ((owner, name), value) in &self.globals {
            if *owner == ns {
                vars.insert(name.clone(), value.clone());
            }
        }
        vars
    }
    fn node(&self, id: NodeId) -> &'a AstNode {
        self.a.get(id).expect("parser supplied invalid node")
    }
    /// Unwrap the parser's argument nodes in source order. Each wrapper points
    /// to the original expression, including a possible borrow or nested call.
    fn args(&self, c: &LmkFunctionCall) -> Vec<NodeId> {
        c.arguments
            .iter()
            .map(|&i| self.node(i).as_identifier().unwrap().tagged.unwrap())
            .collect()
    }
}

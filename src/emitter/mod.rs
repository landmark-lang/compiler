//! Typed lowering into one translation unit and its public declarations.
mod assembly;
mod calls;
mod drop;
mod enums;
mod errors;
mod expression;
mod function;
mod reflection;
mod regions;
mod types;
mod worker;
use crate::resolver::access::Access;
use crate::semantic::{
    calls::{Argument, BoundCall, Call, Lookup},
    Semantics, Sub, Ty,
};
use crate::{
    ast::*,
    optimizer::{self, Constant},
    resolver::symbols::{attr, Symbols},
};
use std::collections::{BTreeMap, HashMap, HashSet};
type Res<T> = Result<T, String>;
/// One package's C declarations and definitions. The build driver writes the
/// header first and supplies its include directive when writing the body.
pub struct Program {
    pub header: String,
    pub body: String,
    /// Optional native dependencies reached by the emitted package.
    pub modules: crate::runtime::NativeModules,
    /// Reached C declarations, frozen before checking discarded functions.
    pub bridges: Vec<crate::ffi::Bridge>,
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
    /// Only storage introduced by a local or global declaration owns cleanup.
    named: Option<NodeId>,
    /// Destination of stores through a global, captured field or receiver.
    storage: Option<String>,
    /// Snapshotting a lambda has no arbitrary argument side effects. It can
    /// use a task's explicit destination as soon as that argument is bound.
    inline_capture: bool,
    owner_flag: Option<String>,
}
impl Value {
    fn new(ty: Ty, code: impl Into<String>) -> Self {
        Self {
            ty,
            code: code.into(),
            place: false,
            writable: false,
            constant: None,
            named: None,
            storage: None,
            inline_capture: false,
            owner_flag: None,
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
    /// Only callbacks may use an expression body with a void result.
    callback: bool,
    /// All lexical branches contribute to one anonymous function's return type.
    inferred_return: Option<std::rc::Rc<std::cell::OnceCell<Ty>>>,
    loops: usize,
    deferred: Vec<(usize, String)>,
    in_cleanup: bool,
    recover: Option<String>,
    trace: bool,
    /// The generated trace frame supplies task identity, even after await.
    direct_task: bool,
    worker: bool,
    /// Only the direct expression of a namespace binding is known to
    /// execute during global initialization. Function bodies get a new scope.
    initializing_global: bool,
    /// This permission is lexical. A new function or closure gets its own flag.
    allow_unsafe: bool,
    receiver: bool,
    standalone: bool,
    /// No task or unwind state exists in the static image.
    freestanding: bool,
    /// Only the non-recursive entry may introduce fixed literal storage.
    entry: bool,
    ns: NodeId,
    comptime: HashSet<String>,
    runtime_branch: bool,
}
impl Scope {
    fn access(&self) -> Access {
        Access::new(self.ns, self.sub.get("Self").map_or("", |ty| ty.0.as_str()))
    }
}
/// Source-level results of a check. Node IDs are valid only in the supplied
/// arena. Preserve multiple instantiations of the same generic body instead
/// of silently overwriting one specialization's types with another's.
#[derive(Default)]
pub struct CheckFacts {
    pub types: BTreeMap<NodeId, std::collections::BTreeSet<Ty>>,
    pub calls: BTreeMap<NodeId, std::collections::BTreeSet<NodeId>>,
    pub receivers: BTreeMap<NodeId, std::collections::BTreeSet<Ty>>,
    /// Accessible receiver members for incomplete property expressions.
    pub members: BTreeMap<NodeId, BTreeMap<NodeId, String>>,
    /// Member sites checked in the isolated specialization of a pool job.
    /// One declaration may also be called normally, with a wider API.
    pub worker_sites: HashSet<NodeId>,
    /// Direct launches during global initialization always fail with EBUSY.
    /// Editors can flag these without executing the initializer.
    pub global_thread_starts: std::collections::BTreeSet<NodeId>,
    errors: Vec<String>,
    site: Option<NodeId>,
}

/// Bound compiler work for recursively expanding comptime arguments.
const SPECIALIZATION_LIMIT: usize = 1000;

/// State shared by all specializations in a package.
///
/// Collect forwards, layouts, prototypes and bodies separately. Discovering
/// a new type while lowering a body must put its declaration before the body.
/// The type codes also identify allocations during erased reference recovery.
struct Generator<'a> {
    facts: Option<&'a mut CheckFacts>,
    a: &'a AstArena,
    symbols: Symbols,
    codes: BTreeMap<Ty, usize>,
    definitions: String,
    forwards: String,
    prototypes: String,
    body: String,
    seen: HashSet<String>,
    callback_results: HashMap<String, Ty>,
    globals: BTreeMap<(NodeId, String), Value>,
    specializations: HashMap<(NodeId, String), usize>,
    level: u8,
    app: bool,
    global_drops: Vec<String>,
    freestanding: bool,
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
    lower(a, namespaces, root, app, level, None, Default::default())
}

/// Lower with the same target used for selecting package inputs.
pub(crate) fn emit_target(
    a: &mut AstArena,
    namespaces: &[NodeId],
    root: NodeId,
    app: bool,
    level: u8,
    target: crate::config::Target,
) -> Res<Program> {
    lower(a, namespaces, root, app, level, None, target)
}

/// Check a source graph with the same type selection, ownership rules and
/// mandatory constant evaluator used by a build. No artifact is assembled,
/// no native tool is run and the caller retains partial facts on failure.
pub fn check(
    a: &mut AstArena,
    namespaces: &[NodeId],
    root: NodeId,
    app: bool,
    facts: &mut CheckFacts,
) -> Res<()> {
    *facts = CheckFacts::default();
    if let Err(message) = lower(a, namespaces, root, app, 0, Some(facts), Default::default()) {
        facts.errors.push(message);
    }
    // A body can be visited first as an ordinary function and later as a
    // pool worker, or in reverse order. Restrict candidates after both visits.
    for site in &facts.worker_sites {
        if let Some(members) = facts.members.get_mut(site) {
            members.retain(|&id, _| a.get(id).is_some_and(worker::permitted_method));
        }
    }
    if facts.errors.is_empty() {
        Ok(())
    } else {
        Err(std::mem::take(&mut facts.errors).join("\0"))
    }
}

fn lower<'a>(
    a: &'a mut AstArena,
    namespaces: &[NodeId],
    root: NodeId,
    app: bool,
    level: u8,
    facts: Option<&'a mut CheckFacts>,
    target: crate::config::Target,
) -> Res<Program> {
    let freestanding = target.freestanding;
    let mut symbols = Symbols::resolve(a, namespaces)?;
    symbols.target = target;
    optimizer::optimize(a, &symbols, level);
    let mut g = Generator {
        facts,
        a,
        symbols,
        codes: BTreeMap::new(),
        definitions: String::new(),
        forwards: String::new(),
        prototypes: String::new(),
        body: String::new(),
        seen: HashSet::new(),
        callback_results: HashMap::new(),
        globals: BTreeMap::new(),
        specializations: HashMap::new(),
        level,
        app,
        global_drops: vec![],
        freestanding,
    };
    let mut init = String::new();
    let mut scope = Scope {
        freestanding,
        ..Scope::default()
    };
    scope.initializing_global = true;
    for id in g.symbols.globals.clone() {
        let n = g.node(id);
        scope.ns = n.context.unwrap();
        scope.vars = g.module_vars(scope.ns);
        if let Err(message) = g.local(&mut scope, id, &mut init, &[]) {
            // The editor can continue with independent declarations. Never
            // publish a global whose initializer failed to produce a value.
            let Some(facts) = g.facts.as_mut() else {
                return Err(error(n, message));
            };
            facts.errors.push(error(n, message));
            continue;
        }
        if g.globals
            .insert((scope.ns, n.id.clone()), scope.vars[&n.id].clone())
            .is_some()
        {
            return Err(error(n, "Duplicate global binding"));
        }
    }
    scope.initializing_global = false;
    for &id in &g.symbols.checks {
        scope.ns = g.node(id).context.unwrap_or(root);
        scope.vars = g.module_vars(scope.ns);
        g.compile_block(&mut scope, id)?;
    }
    let mut main = None;
    let mut panic = None;
    let mut exit = None;
    let (mut roots, mut check_only) = optimizer::declaration_plan(a, root, app, level);
    if freestanding {
        // Select the same entry graph at every optimization level.
        roots.retain(|&id| {
            if g.node(id).id == "main" {
                true
            } else {
                check_only.push(id);
                false
            }
        });
    }
    // Independent top-level bodies get their own diagnostics. Failed
    // emission never reaches the native toolchain or the artifact cache.
    let mut diagnostics = g.semantics().declared_matches(root);
    for id in roots {
        let n = g.node(id);
        let func = match g.specialize(id, Sub::new(), None, &BTreeMap::new()) {
            Ok(sig) => sig,
            Err(message) => {
                diagnostics.push(error(n, message));
                continue;
            }
        };
        match n.id.as_str() {
            "main" if app => {
                if freestanding && !func.params.is_empty() {
                    return Err(error(
                        n,
                        "Freestanding requires fn main() without an environment",
                    ));
                }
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
    // A recovered graph may contain incomplete types. Keep independent
    // method diagnostics but do not materialize reflection for invalid bodies.
    // Clean editor graphs continue through the build's final layout checks.
    if let Some(facts) = g.facts.as_mut() {
        if app && main.is_none() && diagnostics.is_empty() {
            diagnostics.push("Application has no main function".into());
        }
        if !diagnostics.is_empty() || !facts.errors.is_empty() {
            diagnostics.append(&mut facts.errors);
            g.check_remaining(root, &mut diagnostics);
            return Err(diagnostics.join("\0"));
        }
    }
    if !diagnostics.is_empty() {
        for id in check_only {
            if let Err(msg) = g.specialize(id, Sub::new(), None, &BTreeMap::new()) {
                diagnostics.push(error(g.node(id), msg));
            }
        }
        return Err(diagnostics.join("\0"));
    }
    if freestanding {
        let main = main.ok_or("Freestanding application has no main function")?;
        let program = Program {
            header: format!(
                "{}\n{}{}{}",
                include_str!("freestanding.h"),
                g.forwards,
                g.definitions,
                g.prototypes
            ),
            body: format!(
                "{}\n_Noreturn void _start(void) {{ {init}{main} lm_exit(0); }}\n",
                g.body
            ),
            modules: Default::default(),
            bridges: vec![],
        };
        // A hosted helper that is never called need not link into this image.
        g.freestanding = false;
        g.check_remaining(root, &mut diagnostics);
        return if diagnostics.is_empty() {
            Ok(program)
        } else {
            Err(diagnostics.join("\0"))
        };
    }
    // Materialize types mentioned only by a nested compile-time query.
    for ty in g.symbols.registry.types() {
        g.register(&ty)?;
    }
    g.emit_lookup()?;
    if app {
        let main = main.ok_or("Application has no main function")?;
        g.body+=&format!("void *lmk$onPanic(void *receiver,lmk_Context ctx,...) {{ (void)receiver; (void)ctx; {} return NULL; }}\nvoid *lmk$onExit(void *receiver,lmk_Context ctx,...) {{ (void)receiver; (void)ctx; {} return NULL; }}\n",panic.unwrap_or_default(),exit.unwrap_or_default());
        if !g.global_drops.is_empty() {
            g.body += "static void lm_destroy_globals(void){\n";
            for cleanup in g.global_drops.iter().rev() {
                g.body += cleanup;
            }
            g.body += "}\n";
            init = "lm_register_global_cleanup(lm_destroy_globals);\n".to_owned() + &init;
        }
        // Metadata is immutable and shared. Initializers and their drop
        // guards belong to the loop that owns each global cell.
        if !init.is_empty() {
            g.body += &format!("static void lm_initialize_globals(void){{\n{init}}}\n");
            init = "lm_register_global_init(lm_initialize_globals); lm_init_loop_globals(); if(lm_task_unwinding()) return;\n".into();
        }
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
            "#pragma once\n#include <lmk/values.h>\n_Static_assert(LMK_SDK_ABI == {}, \"Landmark SDK ABI mismatch\");\n{}{}{}",
            crate::config::SDK_ABI,
            g.forwards, g.definitions, g.prototypes
        ),
        body: std::mem::take(&mut g.body),
        bridges: g.symbols.bridges.values().filter(|b| g.seen.contains(&b.name)).cloned().collect(),
        modules: crate::runtime::NativeModules {
            markup: g.seen.contains("lm_parse_markup"),
            // Imports alone do not require the optional HTTP/2 or TLS providers.
            http: g.seen.iter().any(|symbol| symbol.starts_with("lm_http_")),
            http2: g.seen.iter().any(|symbol| symbol.starts_with("lm_h2_")),
            tls: g.seen.iter().any(|symbol| symbol.starts_with("lm_tls_")),
        },
    };
    // Check unused concrete methods in the CLI and editor alike, after
    // freezing the program so the checks cannot affect emitted metadata.
    g.check_remaining(root, &mut diagnostics);
    if diagnostics.is_empty() {
        Ok(program)
    } else {
        Err(diagnostics.join("\0"))
    }
}
impl<'a> Generator<'a> {
    /// Already visited signatures short-circuit in specialize_mode. Skip
    /// symbolic owners and parameters that require a concrete staged value.
    fn check_remaining(&mut self, root: NodeId, diagnostics: &mut Vec<String>) {
        let mut entries: Vec<_> = self
            .symbols
            .functions
            .iter()
            .flat_map(|((owner, _), ids)| ids.iter().map(move |&id| (id, owner.clone())))
            .collect();
        entries.sort_unstable();
        for (id, owner) in entries {
            let n = self.node(id);
            let f = n.as_function().unwrap();
            if n.context
                .is_some_and(|ns| ns != root && self.node(ns).id.starts_with("std::"))
                || n.flags & (FLAG_COMPTIME | FLAG_EXTERNAL) != 0
                || f.generic_template.is_some()
                || f.params
                    .iter()
                    .any(|&p| self.node(p).flags & FLAG_COMPTIME != 0)
            {
                continue;
            }
            let sub = if owner.is_empty() {
                Sub::new()
            } else {
                let ty = Ty::simple(&owner);
                if !self.symbols.applicable(id, &ty) {
                    continue;
                }
                let Ok(sub) = self.semantics().owner(&ty) else {
                    continue;
                };
                sub
            };
            if let Err(msg) = self.specialize(id, sub, None, &BTreeMap::new()) {
                diagnostics.push(error(n, msg));
            }
        }
    }

    /// Give local globals priority and omit ambiguous imported names. A
    /// qualified lookup reads the original module slot directly.
    fn module_vars(&self, ns: NodeId) -> BTreeMap<String, Value> {
        let mut vars = BTreeMap::new();
        let mut seen = HashSet::new();
        if let Some(module) = self.node(ns).as_namespace() {
            for ((owner, name), value) in &self.globals {
                if module.imports.contains(owner)
                    && self.symbols.global_access(self.a, ns, *owner, name).is_ok()
                {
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

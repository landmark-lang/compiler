//! Immutable declaration index, shared by specialization and constant evaluation.
//! The AST keeps call targets intact. A single node may have different bindings
//! and different concrete types in separate generic instantiations.
use crate::{
    ast::*,
    semantic::{Implementation, Sub, Ty},
};
use std::collections::{HashMap, HashSet};

/// Look up an attribute payload after the parser has checked uniqueness.
pub fn attr<'a>(n: &'a AstNode, key: &str) -> Option<&'a str> {
    n.attributes
        .iter()
        .find(|(k, _)| k == key)
        .map(|(_, v)| v.as_str())
}
/// Locate a binding or expression's lexical function, including lambdas.
/// Namespace initializers have no function and use static storage.
fn enclosing_function(a: &AstArena, id: NodeId) -> Option<NodeId> {
    let mut parent = a.get(id)?.parent;
    while let Some(p) = parent {
        let node = a.get(p)?;
        if node.as_function().is_some() {
            return Some(p);
        }
        parent = node.parent.filter(|&next| next != p);
    }
    None
}

/// Declaration index for a complete package. Free functions use an empty
/// owner. Operator keys include the receiver in the total parameter count.
#[derive(Default)]
pub struct Symbols {
    /// Constant evaluation and emission share one immutable target per graph.
    pub(crate) target: crate::config::Target,
    pub registry: crate::semantic::layout::TypeRegistry,
    /// Checked user C imports, in declaration order for reproducible output.
    pub bridges: std::collections::BTreeMap<NodeId, crate::ffi::Bridge>,
    pub types: HashMap<String, NodeId>,
    /// The first namespace loaded for each resolved source tree represents
    /// that library. Comparisons are independent of names and import aliases.
    libraries: HashMap<NodeId, NodeId>,
    /// Only packages present at several revisions need separate free-function
    /// overload sets. Each importing library sees its own graph edges.
    parallel_releases: HashSet<NodeId>,
    dependencies: HashSet<(NodeId, NodeId)>,
    restricted_types: HashMap<String, (NodeId, u32)>,
    scoped: HashMap<(NodeId, String), String>,
    imports: HashMap<NodeId, HashSet<NodeId>>,
    pub functions: HashMap<(String, String), Vec<NodeId>>,
    pub operators: HashMap<(String, String, usize), Vec<NodeId>>,
    pub bases: HashMap<String, NodeId>,
    pub implementations: Vec<Implementation>,
    pub(super) method_owners: HashMap<NodeId, Ty>,
    pub(super) inherited: HashMap<NodeId, String>,
    pub globals: Vec<NodeId>,
    pub checks: Vec<NodeId>,
    /// Declaration identities that need an arena cell for a syntactic borrow.
    /// A name in another function never forces a local into addressable storage.
    pub addressed: HashSet<NodeId>,
    pub aliases: HashMap<(NodeId, String), NodeId>,
}
impl Symbols {
    /// Collect declarations before pairing implementations with base attributes.
    /// This makes operator inheritance independent of import order. Record
    /// borrowed binding names conservatively for address-stable storage.
    pub fn resolve(a: &AstArena, namespaces: &[NodeId]) -> Result<Self, String> {
        let mut s = Self::default();
        s.index_modules(a, namespaces)?;
        let mut members = vec![];
        let mut implementations = vec![];
        for &ns in namespaces {
            let space = a.get(ns).unwrap();
            for &id in &space.as_namespace().unwrap().children.children {
                let n = a.get(id).unwrap();
                if n.kind == AstKind::CompileTime {
                    s.checks.push(id);
                    continue;
                }
                let (name, children) = match &n.value {
                    AstValue::Base(_) => continue,
                    AstValue::BaseImplementation(b) => {
                        let name = b
                            .class
                            .as_ref()
                            .ok_or("An implementation requires an owner and a body")?
                            .typename
                            .split('[')
                            .next()
                            .unwrap()
                            .to_owned();
                        let name = s.type_key(ns, &name)?;
                        if !s.types.contains_key(&name) {
                            return Err(format!("Unknown implementation owner {name}"));
                        }
                        let base = b
                            .base
                            .as_ref()
                            .map(|d| d.typename.split('[').next().unwrap())
                            .unwrap_or("");
                        let declaration = a.get(s.types[&name]).unwrap();
                        if base.is_empty()
                            && declaration.flags & FLAG_FINAL != 0
                            && declaration.context != Some(ns)
                        {
                            return Err(format!(
                                "Cannot extend final class {name} outside its namespace"
                            ));
                        }
                        implementations.push((name.clone(), id));
                        (name, b.children.children.clone())
                    }
                    AstValue::Function(_) => (String::new(), vec![id]),
                    AstValue::Variable(v) => {
                        if !v
                            .initial_value
                            .is_some_and(|v| a.get(v).unwrap().kind == AstKind::Namespace)
                        {
                            s.globals.push(id);
                        }
                        continue;
                    }
                    _ => {
                        let key = s.type_key(ns, &n.id)?;
                        let children = match &n.value {
                            AstValue::Class(c) => c.children.children.clone(),
                            AstValue::Enum(e) => e.children.children.clone(),
                            _ => vec![],
                        };
                        (key, children)
                    }
                };
                for m in children {
                    members.push((name.clone(), m, space.id.starts_with("std::")));
                }
            }
        }
        for (name, id) in implementations {
            let node = a.get(id).unwrap();
            super::contracts::validate(a, &mut s, &name, id)
                .map_err(|msg| format!("{}:{}:{}: {msg}", node.source, node.line, node.column))?;
        }
        super::contracts::headers(a, &s)?;
        let mut exports = HashSet::new();
        let mut contracts = HashMap::new();
        for (owner, id, std) in members {
            let n = a.get(id).unwrap();
            let Some(f) = n.as_function() else { continue };
            if n.flags & FLAG_UNSAFE != 0 && n.flags & FLAG_COMPTIME != 0 {
                return Err(format!(
                    "{}:{}:{}: Unsafe functions cannot be comptime",
                    n.source, n.line, n.column
                ));
            }
            if n.flags & FLAG_EXTERNAL != 0 {
                let binding =
                    crate::ffi::Bridge::resolve(crate::semantic::Semantics { a, symbols: &s }, id)
                        .map_err(|msg| format!("{}:{}:{}: {msg}", n.source, n.line, n.column))?;
                if contracts
                    .insert(binding.symbol.clone(), binding.contract.clone())
                    .is_some_and(|previous| previous != binding.contract)
                {
                    return Err(format!(
                        "{}:{}:{}: Conflicting C contracts for {}",
                        n.source, n.line, n.column, binding.symbol
                    ));
                }
                s.bridges.insert(id, binding);
            }
            if f.generic_template.is_some() {
                let ctx = crate::semantic::Semantics { a, symbols: &s };
                let sub = if owner.is_empty() {
                    Sub::new()
                } else {
                    let t = s
                        .method_owners
                        .get(&id)
                        .cloned()
                        .map(Ok)
                        .unwrap_or_else(|| {
                            super::contracts::receiver(ctx, &owner, id, None).map(|v| v.0)
                        })?;
                    ctx.owner(&t)?
                };
                super::contracts::signature(ctx, n, sub)
                    .map_err(|msg| format!("{}:{}:{}: {msg}", n.source, n.line, n.column))?;
            }
            if n.flags & FLAG_EXPORTED != 0 && n.scope & SCOPE_LIBRARY != 0 {
                return Err(format!("Cannot export __library__ method {}", n.id));
            }
            if n.flags & FLAG_EXPORTED != 0 && !exports.insert((s.export_scope(n), &n.id)) {
                return Err(format!("Duplicate exported name {}", n.id));
            }
            if !std && (attr(n, "native").is_some() || attr(n, "intrinsic").is_some()) {
                return Err("Only the standard library may declare compiler intrinsics".into());
            }
            s.register_operator(a, &owner, id)
                .map_err(|msg| format!("{}:{}:{}: {msg}", n.source, n.line, n.column))?;
            s.functions
                .entry((owner, n.id.clone()))
                .or_default()
                .push(id);
        }
        // Keep shadowed bindings conservative within one function. A
        // closure snapshots captured fields into an arena of its own, so
        // borrowing one of those fields does not borrow the original local.
        let mut borrowed = HashMap::<Option<NodeId>, HashSet<&str>>::new();
        for i in 0..a.len() {
            if let Some(e) = a.get(i).unwrap().as_expression() {
                if e.operator == Some(AstOp::ObjectReference) {
                    let mut head = a.get(e.right.unwrap()).unwrap();
                    while let Some(p) = head.as_property_reference() {
                        head = a.get(p.head.unwrap()).unwrap();
                    }
                    borrowed
                        .entry(enclosing_function(a, i))
                        .or_default()
                        .insert(&head.id);
                }
            }
        }
        if !borrowed.is_empty() {
            for i in 0..a.len() {
                let binding = a.get(i).unwrap();
                if binding.as_variable().is_some()
                    && borrowed
                        .get(&enclosing_function(a, i))
                        .is_some_and(|names| names.contains(binding.id.as_str()))
                {
                    s.addressed.insert(i);
                }
            }
        }
        Ok(s)
    }
    /// Collect aliases first so an implementation can precede the declaration
    /// it extends. Qualify only colliding types to preserve existing public ABI
    /// spellings for unambiguous declarations.
    fn index_modules(&mut self, a: &AstArena, namespaces: &[NodeId]) -> Result<(), String> {
        let mut by_name: HashMap<String, Vec<(NodeId, NodeId)>> = HashMap::new();
        let mut roots = HashMap::new();
        for &ns in namespaces {
            let module = a.get(ns).unwrap().as_namespace().unwrap();
            if !module.library_root.is_empty() {
                self.libraries
                    .insert(ns, *roots.entry(&module.library_root).or_insert(ns));
            }
            self.imports
                .insert(ns, module.imports.iter().copied().collect());
            for &id in &module.children.children {
                let n = a.get(id).unwrap();
                match &n.value {
                    AstValue::Class(_)
                    | AstValue::Enum(_)
                    | AstValue::TypeAlias(_)
                    | AstValue::Base(_) => {
                        by_name.entry(n.id.clone()).or_default().push((ns, id));
                    }
                    AstValue::Variable(v) => {
                        if let Some(t) = v
                            .initial_value
                            .filter(|&i| a.get(i).unwrap().kind == AstKind::Namespace)
                        {
                            if self.aliases.insert((ns, n.id.clone()), t).is_some() {
                                return Err(format!("Duplicate import alias {}", n.id));
                            }
                        }
                    }
                    _ => (),
                }
            }
        }
        let mut releases = HashMap::new();
        for (&ns, &library) in &self.libraries {
            let module = a.get(ns).unwrap();
            if let Some((name, _)) = module.id.split_once('@') {
                if let Some(previous) = releases.insert(name, library) {
                    if previous != library {
                        self.parallel_releases.extend([previous, library]);
                    }
                }
            }
            for target in &self.imports[&ns] {
                if let Some(&dependency) = self.libraries.get(target) {
                    self.dependencies.insert((library, dependency));
                }
            }
        }
        for (name, entries) in by_name {
            for &(ns, id) in &entries {
                let key = if entries.len() == 1 {
                    name.clone()
                } else {
                    format!("ns{ns}_{name}")
                };
                let scope = a.get(id).unwrap().scope & (SCOPE_INTERNAL | SCOPE_LIBRARY);
                if scope != 0 {
                    self.restricted_types.insert(key.clone(), (ns, scope));
                }
                let index = if a.get(id).unwrap().as_base().is_some() {
                    &mut self.bases
                } else {
                    &mut self.types
                };
                if index.insert(key.clone(), id).is_some()
                    || self.scoped.insert((ns, name.clone()), key).is_some()
                {
                    return Err(format!("Duplicate type {name}"));
                }
            }
        }
        Ok(())
    }

    /// Missing module identities grant no privileges across namespaces.
    pub fn same_library(&self, caller: NodeId, source: NodeId) -> bool {
        caller == source
            || self
                .libraries
                .get(&caller)
                .is_some_and(|id| Some(id) == self.libraries.get(&source))
    }

    /// Keep the public ABI name of a standalone export. Two imported
    /// revisions cannot occupy the same C linker symbol in one program.
    pub fn export_scope(&self, function: &AstNode) -> Option<NodeId> {
        let library = *self.libraries.get(&function.context?)?;
        self.parallel_releases.contains(&library).then_some(library)
    }

    /// Apply the same package boundary to calls, callbacks and constant
    /// evaluation. An explicit alias has already chosen a particular module.
    pub fn free_functions(&self, arena: &AstArena, caller: NodeId, name: &str) -> Vec<NodeId> {
        let mut ids = self.candidates("", name);
        if !self.parallel_releases.is_empty() {
            ids.retain(|&id| {
                let Some(target) = self.export_scope(arena.get(id).unwrap()) else {
                    return true;
                };
                self.libraries.get(&caller).is_some_and(|&owner| {
                    owner == target || self.dependencies.contains(&(owner, target))
                })
            });
        }
        ids
    }

    /// Resolve alias-qualified names exactly. For an unqualified collision
    /// prefer a local declaration, then a unique direct import.
    pub fn type_key(&self, ns: NodeId, name: &str) -> Result<String, String> {
        let key = self.lookup_type(ns, name)?;
        self.check_type_access(ns, &key, name)?;
        Ok(key)
    }

    /// Also check the resolved owner when an inferred receiver has no type token.
    pub(super) fn check_type_access(
        &self,
        ns: NodeId,
        key: &str,
        name: &str,
    ) -> Result<(), String> {
        if let Some(&(module, scope)) = self.restricted_types.get(key) {
            if let Some(denied) = super::access::Access::denied(
                scope,
                module == ns,
                self.same_library(ns, module),
                false,
            ) {
                return Err(format!("Cannot access {denied} type {name}"));
            }
        }
        Ok(())
    }

    fn lookup_type(&self, ns: NodeId, name: &str) -> Result<String, String> {
        if let Some((alias, item)) = name.split_once("::") {
            let target = self
                .aliases
                .get(&(ns, alias.into()))
                .ok_or_else(|| format!("Unknown module alias {alias}"))?;
            return self
                .scoped
                .get(&(*target, item.into()))
                .cloned()
                .ok_or_else(|| format!("Unknown type {name}"));
        }
        if let Some(local) = self.scoped.get(&(ns, name.into())) {
            return Ok(local.clone());
        }
        if self.types.contains_key(name) || self.bases.contains_key(name) {
            return Ok(name.into());
        }
        let mut imports = self
            .imports
            .get(&ns)
            .into_iter()
            .flatten()
            .filter_map(|&target| self.scoped.get(&(target, name.into())));
        let first = imports.next();
        if imports.next().is_some() {
            return Err(format!(
                "Ambiguous type {name}, qualify it with a module alias"
            ));
        }
        Ok(first.cloned().unwrap_or_else(|| name.into()))
    }

    /// A specialized implementation is available only for a receiver
    /// matching its declared owner. Ordinary class methods have no filter.
    pub fn applicable(&self, id: NodeId, owner: &Ty) -> bool {
        self.method_owners
            .get(&id)
            .is_none_or(|pattern| pattern.accepts(owner, &mut Sub::new()))
    }

    /// Return declarations sharing an owner and name for overload selection.
    pub fn candidates(&self, owner: &str, name: &str) -> Vec<NodeId> {
        self.functions
            .get(&(owner.to_owned(), name.to_owned()))
            .cloned()
            .unwrap_or_default()
    }
}

impl Symbols {
    /// Look up an inherited spelling without changing source annotations.
    pub fn operator_of(&self, id: NodeId) -> Option<&str> {
        self.inherited.get(&id).map(String::as_str)
    }
}

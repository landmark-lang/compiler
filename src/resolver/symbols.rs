//! Immutable declaration index, shared by specialization and constant evaluation.
//! The AST keeps call targets intact. A single node may have different bindings
//! and different concrete types in separate generic instantiations.
use crate::ast::*;
use std::collections::{HashMap, HashSet};

/// Look up an attribute payload after the parser has checked uniqueness.
pub fn attr<'a>(n: &'a AstNode, key: &str) -> Option<&'a str> {
    n.attributes
        .iter()
        .find(|(k, _)| k == key)
        .map(|(_, v)| v.as_str())
}
/// Declaration index for a complete package. Free functions use an empty
/// owner. Operator keys include the receiver in the total parameter count.
#[derive(Default)]
pub struct Symbols {
    pub types: HashMap<String, NodeId>,
    /// Canonical keys for declarations sharing a source name across modules.
    scoped: HashMap<(NodeId, String), String>,
    imports: HashMap<NodeId, HashSet<NodeId>>,
    pub functions: HashMap<(String, String), Vec<NodeId>>,
    pub operators: HashMap<(String, String, usize), String>,
    pub bases: HashSet<(String, String)>,
    pub globals: Vec<NodeId>,
    pub checks: Vec<NodeId>,
    pub addressed: HashSet<String>,
    pub aliases: HashMap<(NodeId, String), NodeId>,
}
impl Symbols {
    /// Collect declarations before pairing implementations with base attributes.
    /// This makes operator inheritance independent of import order. Record
    /// borrowed binding names conservatively for address-stable storage.
    pub fn resolve(a: &AstArena, namespaces: &[NodeId]) -> Result<Self, String> {
        let mut s = Self::default();
        s.index_modules(a, namespaces)?;
        let mut base_ops = HashMap::new();
        let mut members = vec![];
        let mut bases = HashMap::new();
        let mut implementations = vec![];
        for &ns in namespaces {
            let space = a.get(ns).unwrap();
            for &id in &space.as_namespace().unwrap().children.children {
                let n = a.get(id).unwrap();
                if n.kind == AstKind::CompileTime {
                    s.checks.push(id);
                    continue;
                }
                let (name, children, base) = match &n.value {
                    AstValue::Base(b) => {
                        if bases.insert(n.id.clone(), b).is_some() {
                            return Err(format!("Duplicate base {}", n.id));
                        }
                        for &m in &b.children.children {
                            let method = a.get(m).unwrap();
                            if let Some(op) = attr(method, "operator") {
                                base_ops.insert((n.id.clone(), method.id.clone()), op.to_owned());
                            }
                        }
                        continue;
                    }
                    AstValue::BaseImplementation(b) => {
                        let name = b
                            .class
                            .as_ref()
                            .unwrap()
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
                        if !base.is_empty() {
                            s.bases.insert((name.clone(), base.into()));
                            implementations.push((base, b));
                        }
                        (name, b.children.children.clone(), base.to_owned())
                    }
                    AstValue::Function(_) => (String::new(), vec![id], String::new()),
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
                        (key, children, String::new())
                    }
                };
                for m in children {
                    members.push((name.clone(), m, base.clone(), space.id.starts_with("std::")));
                }
            }
        }
        for (name, implementation) in implementations {
            let base = bases
                .get(name)
                .ok_or_else(|| format!("Unknown base {name}"))?;
            super::contracts::validate(a, base, implementation)?;
        }
        let mut exports = HashSet::new();
        for (owner, id, base, std) in members {
            let n = a.get(id).unwrap();
            let Some(f) = n.as_function() else { continue };
            if n.flags & FLAG_EXPORTED != 0 && !exports.insert(&n.id) {
                return Err(format!("Duplicate exported name {}", n.id));
            }
            if !std && (attr(n, "native").is_some() || attr(n, "intrinsic").is_some()) {
                return Err("Only the standard library may declare compiler intrinsics".into());
            }
            if let Some(op) = attr(n, "operator")
                .or_else(|| base_ops.get(&(base, n.id.clone())).map(String::as_str))
            {
                let arity = match op {
                    "-" if f.params.len() == 1 => 1,
                    "!" | "as" => 1,
                    "[]=" => 3,
                    "+" | "-" | "*" | "/" | "/~" | "%" | "==" | "!=" | "<" | ">" | "<=" | ">="
                    | "&" | "|" | "^" | "<<" | ">>" | "[]" | "=" | "+=" | "-=" | "*=" | "/="
                    | "%=" => 2,
                    _ => return Err(format!("Unknown or reserved operator {op}")),
                };
                if owner.is_empty()
                    || f.params.len() != arity
                    || a.get(f.params[0]).unwrap().id != "this"
                {
                    return Err(format!("Invalid receiver or arity for #operator({op})"));
                }
                if matches!(op, "=" | "+=" | "-=" | "*=" | "/=" | "%=" | "[]=")
                    && a.get(f.params[0]).unwrap().flags & FLAG_MUTABLE == 0
                {
                    return Err(format!("Operator {op} requires mut this"));
                }
                if matches!(op, "==" | "!=" | "<" | ">" | "<=" | ">=" | "!")
                    && f.return_type
                        .as_ref()
                        .is_none_or(|t| t.typename != "boolean")
                {
                    return Err(format!("Operator {op} must return boolean"));
                }
                let key = (owner.clone(), op.to_owned(), arity);
                if s.operators
                    .insert(key, n.id.clone())
                    .is_some_and(|old| old != n.id)
                {
                    return Err(format!("Conflicting operator {op} on {owner}"));
                }
            }
            s.functions
                .entry((owner, n.id.clone()))
                .or_default()
                .push(id);
        }
        for i in 0..a.len() {
            if let Some(e) = a.get(i).unwrap().as_expression() {
                if e.operator == Some(AstOp::ObjectReference) {
                    let mut head = a.get(e.right.unwrap()).unwrap();
                    while let Some(p) = head.as_property_reference() {
                        head = a.get(p.head.unwrap()).unwrap();
                    }
                    s.addressed.insert(head.id.clone());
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
        for &ns in namespaces {
            let module = a.get(ns).unwrap().as_namespace().unwrap();
            self.imports
                .insert(ns, module.imports.iter().copied().collect());
            for &id in &module.children.children {
                let n = a.get(id).unwrap();
                match &n.value {
                    AstValue::Class(_) | AstValue::Enum(_) | AstValue::TypeAlias(_) => {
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
        for (name, entries) in by_name {
            for &(ns, id) in &entries {
                let key = if entries.len() == 1 {
                    name.clone()
                } else {
                    format!("ns{ns}_{name}")
                };
                if self.types.insert(key.clone(), id).is_some()
                    || self.scoped.insert((ns, name.clone()), key).is_some()
                {
                    return Err(format!("Duplicate type {name}"));
                }
            }
        }
        Ok(())
    }

    /// Resolve alias-qualified names exactly. For an unqualified collision
    /// prefer a local declaration, then a unique direct import.
    pub fn type_key(&self, ns: NodeId, name: &str) -> Result<String, String> {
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
        if self.types.contains_key(name) {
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

    /// Compile-time aggregate construction and runtime specialization must
    /// agree on positive and negative base constraints.
    pub fn validate_argument(
        &self,
        a: &AstArena,
        node: &AstNode,
        actual: &str,
    ) -> Result<(), String> {
        if let Some(g) = node.as_generic_type() {
            for &filter in &g.filters {
                let name = a.get(filter).unwrap().id.split('[').next().unwrap();
                let numeric = matches!(
                    actual,
                    "byte"
                        | "int"
                        | "int16"
                        | "int32"
                        | "int64"
                        | "int128"
                        | "uint"
                        | "uint16"
                        | "uint32"
                        | "uint64"
                        | "uint128"
                        | "float32"
                        | "float64"
                );
                let matches = actual == name
                    || self.bases.contains(&(actual.into(), name.into()))
                    || (name == "NumberType" && numeric);
                if matches == g.disallow {
                    return Err(format!("{actual} violates constraint on {}", node.id));
                }
            }
        }
        Ok(())
    }
    /// Return declarations sharing an owner and name for overload selection.
    pub fn candidates(&self, owner: &str, name: &str) -> Vec<NodeId> {
        self.functions
            .get(&(owner.to_owned(), name.to_owned()))
            .cloned()
            .unwrap_or_default()
    }
}

//! Shared, target-independent type identities. Resolution precedes both
//! specialization and interpretation. Only the C backend assigns ABI spellings.
pub mod calls;
mod drop;
pub mod layout;
mod patterns;
mod reflection;
use crate::{ast::*, resolver::symbols::Symbols};
use std::collections::{BTreeMap, HashSet};
type Res<T> = Result<T, String>;

/// Split a parser-normalized name only at the outer argument separators.
/// Names entering this helper have already passed bracket balancing.
pub(crate) fn type_parts(label: &str) -> (&str, Vec<String>) {
    let Some((name, tail)) = label.split_once('[') else {
        return (label, vec![]);
    };
    let args = tail.strip_suffix(']').unwrap_or(tail);
    let mut depth = 0;
    let mut start = 0;
    let mut fields = vec![];
    for (i, b) in args.bytes().enumerate() {
        match b {
            b'[' => depth += 1,
            b']' => depth -= 1,
            b',' if depth == 0 => {
                fields.push(args[start..i].trim().to_owned());
                start = i + 1;
            }
            _ => (),
        }
    }
    if start < args.len() {
        fields.push(args[start..].trim().to_owned());
    }
    (name, fields)
}

/// Generic bindings for one concrete declaration, including its receiver
/// under `Self`. Ordered keys keep specialization names deterministic.
pub type Sub = BTreeMap<String, Ty>;
/// A resolved type and its ordered arguments. Tuples store element types.
/// Function types store the result after the parameters, even for void.
#[derive(Clone, Debug, Default, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub struct Ty(pub String, pub Vec<Ty>);
impl Ty {
    /// Recover a validated aggregate type from a staged value.
    pub fn from_label(label: &str) -> Self {
        let (name, args) = type_parts(label);
        Self(
            name.into(),
            args.iter().map(|t| Self::from_label(t)).collect(),
        )
    }
    pub fn simple(name: &str) -> Self {
        Self(name.into(), vec![])
    }
    pub fn of(name: &str, t: Ty) -> Self {
        Self(name.into(), vec![t])
    }
    pub fn is(&self, name: &str) -> bool {
        self.0 == name
    }
    /// Source-facing name for diagnostics, reflection and constraint errors.
    pub fn label(&self) -> String {
        if self.1.is_empty() {
            return self.0.clone();
        }
        format!(
            "{}[{}]",
            self.0,
            self.1.iter().map(Ty::label).collect::<Vec<_>>().join(", ")
        )
    }
    /// Length-prefix each component to distinguish nested argument lists and
    /// identifiers containing underscores in generated C symbols.
    pub fn key(&self) -> String {
        let mut s = format!("{}_{}", self.0.len(), self.0);
        for t in &self.1 {
            let k = t.key();
            s += &format!("_{}_{k}", k.len());
        }
        s
    }
    pub fn integer(&self) -> bool {
        matches!(
            self.0.as_str(),
            "int"
                | "int16"
                | "int32"
                | "int64"
                | "int128"
                | "byte"
                | "uint"
                | "uint16"
                | "uint32"
                | "uint64"
                | "uint128"
        )
    }
    pub fn float(&self) -> bool {
        matches!(self.0.as_str(), "float32" | "float64")
    }
    /// Only contract validation introduces symbolic parameters. A dollar
    /// prefix cannot collide with a parsed Landmark identifier.
    pub fn symbolic(&self) -> bool {
        self.0.starts_with('$') || self.1.iter().any(Ty::symbolic)
    }
}

/// Borrow the indexed program without capturing a particular execution stage.
#[derive(Clone, Copy)]
pub struct Semantics<'a> {
    pub a: &'a AstArena,
    pub symbols: &'a Symbols,
}

/// Each implementation has one owner pattern and an instantiated base. For
/// example, IndexedCollection[int, T] for List shares a single symbolic T
/// between List[T] and IndexedCollection[int, T].
#[derive(Clone, Debug)]
pub struct Implementation {
    pub id: NodeId,
    pub owner: Ty,
    pub base: Ty,
}

impl Ty {
    /// Match one pattern against a concrete argument. Repeated variables
    /// must agree, including occurrences nested inside callbacks or tuples.
    pub fn accepts(&self, actual: &Ty, bindings: &mut Sub) -> bool {
        if self.0.starts_with('$') {
            let bound = bindings
                .entry(self.0.clone())
                .or_insert_with(|| actual.clone());
            return bound == actual;
        }
        self.0 == actual.0
            && self.1.len() == actual.1.len()
            && self
                .1
                .iter()
                .zip(&actual.1)
                .all(|(a, b)| a.accepts(b, bindings))
    }

    /// Unify two declarations to detect overlap even when neither is fully
    /// concrete. The occurs check prevents recursive substitutions.
    pub fn overlaps(&self, other: &Ty, bindings: &mut Sub) -> bool {
        fn occurs(key: &str, t: &Ty, bindings: &Sub) -> bool {
            key == t.0
                || bindings.get(&t.0).is_some_and(|v| occurs(key, v, bindings))
                || t.1.iter().any(|item| occurs(key, item, bindings))
        }
        if self == other {
            return true;
        }
        if let Some(t) = bindings.get(&self.0).cloned() {
            return t.overlaps(other, bindings);
        }
        if let Some(t) = bindings.get(&other.0).cloned() {
            return self.overlaps(&t, bindings);
        }
        if self.0.starts_with('$') {
            if occurs(&self.0, other, bindings) {
                return false;
            }
            bindings.insert(self.0.clone(), other.clone());
            return true;
        }
        if other.0.starts_with('$') {
            return other.overlaps(self, bindings);
        }
        self.0 == other.0
            && self.1.len() == other.1.len()
            && self
                .1
                .iter()
                .zip(&other.1)
                .all(|(a, b)| a.overlaps(b, bindings))
    }
}

impl Implementation {
    pub fn matches(&self, actual: &Ty, required: &Ty) -> bool {
        let mut bindings = Sub::new();
        self.owner.accepts(actual, &mut bindings) && self.base.accepts(required, &mut bindings)
    }
    pub fn overlaps(&self, other: &Self) -> bool {
        let mut bindings = Sub::new();
        self.owner.overlaps(&other.owner, &mut bindings)
            && self.base.overlaps(&other.base, &mut bindings)
    }
}

/// Return declared parameters without losing their constraint nodes.
pub fn parameters(n: &AstNode) -> &[DataType] {
    let template = match &n.value {
        AstValue::Class(c) => c.generic_template.as_deref(),
        AstValue::Enum(e) => e.generic_template.as_deref(),
        AstValue::TypeAlias(t) => t.generic_template.as_deref(),
        AstValue::Base(b) => b.generic_template.as_deref(),
        AstValue::Function(f) => f.generic_template.as_deref(),
        _ => None,
    };
    template.map(|g| g.list.as_slice()).unwrap_or_default()
}

impl<'a> Semantics<'a> {
    pub fn node(&self, id: NodeId) -> &'a AstNode {
        self.a.get(id).expect("indexed declaration")
    }

    /// Include references from nested lambdas so creating one later can
    /// still snapshot its outer bindings. A member or shadowed identifier
    /// can conservatively match a binding with the same name.
    pub fn capture_names(&self, id: NodeId) -> HashSet<&'a str> {
        let mut names = HashSet::new();
        let root = self.node(id);
        for index in 0..self.a.len() {
            let n = self.node(index);
            if n.source != root.source
                || n.id.is_empty()
                || (n.as_identifier().is_none() && n.as_function_call().is_none())
            {
                continue;
            }
            let mut parent = n.parent;
            while let Some(p) = parent {
                if p == id {
                    names.insert(n.id.as_str());
                    break;
                }
                parent = self.a.get(p).and_then(|node| node.parent);
                if parent == Some(p) {
                    break;
                }
            }
        }
        names
    }

    /// Bind the entire argument list before inspecting filters. A constraint
    /// can refer to a subsequent parameter or to the receiver's Self.
    pub fn bind_all(
        &self,
        sub: &mut Sub,
        params: &[DataType],
        args: &[Ty],
        name: &str,
        check: bool,
    ) -> Res<()> {
        if params.len() != args.len() {
            return Err(format!(
                "{name} expects {} type arguments, got {}",
                params.len(),
                args.len()
            ));
        }
        let mut seen = HashSet::new();
        for (param, ty) in params.iter().zip(args) {
            let node = self.node(param.type_data.ok_or("Missing generic parameter")?);
            if node.as_generic_type().is_none() || !seen.insert(&node.id) {
                return Err(format!(
                    "Invalid or duplicate type parameter {} on {name}",
                    node.id
                ));
            }
            if ty.is("void") || ty.is("Never") {
                return Err(format!("Invalid element type in {name}"));
            }
            sub.insert(node.id.clone(), ty.clone());
        }
        if check {
            for (param, actual) in params.iter().zip(args) {
                let node = self.node(param.type_data.unwrap());
                self.validate_argument(node, actual, sub)?;
            }
        }
        Ok(())
    }

    /// Constraints may denote a concrete type or a base. Numeric primitives
    /// satisfy NumberType intrinsically, with no synthetic method declarations.
    pub fn satisfies(&self, actual: &Ty, expected: &Ty) -> bool {
        actual == expected
            || (expected.is("NumberType")
                && expected.1.is_empty()
                && (actual.integer() || actual.float()))
            || self
                .symbols
                .implementations
                .iter()
                .any(|i| i.matches(actual, expected))
    }

    fn validate_argument(&self, node: &AstNode, actual: &Ty, sub: &Sub) -> Res<()> {
        let generic = node.as_generic_type().ok_or("Missing type parameter")?;
        for &id in &generic.filters {
            let constraint = self
                .node(id)
                .type_operand
                .as_ref()
                .ok_or("Missing generic constraint")?;
            let required = self.pattern(constraint, sub)?;
            if actual.symbolic() || required.symbolic() {
                continue;
            }
            if self.satisfies(actual, &required) == generic.disallow {
                return Err(format!(
                    "{} violates constraint on {} {} {}",
                    actual.label(),
                    node.id,
                    if generic.disallow { "!=" } else { "==" },
                    required.label()
                ));
            }
        }
        Ok(())
    }

    /// An opaque runtime object must enter through its factory. An empty
    /// literal must not forge a native handle or bypass a variant constructor.
    pub fn check_literal(&self, t: &Ty) -> Res<()> {
        if crate::optimizer::primitive_size(&t.0).is_some()
            || matches!(
                t.0.as_str(),
                "Array" | "Environment" | "string" | "fn" | "Never"
            )
        {
            return Err(format!(
                "Opaque type {} cannot be constructed by fields",
                t.label()
            ));
        }
        if self
            .symbols
            .types
            .get(&t.0)
            .and_then(|&id| self.node(id).as_class())
            .is_none()
        {
            return Err(format!("{} is not a class", t.label()));
        }
        Ok(())
    }

    /// Recover the concrete owner frame for field, method and variant lookup.
    pub fn owner(&self, t: &Ty) -> Res<Sub> {
        let mut sub = Sub::from([("Self".into(), t.clone())]);
        if !matches!(t.0.as_str(), "fn" | "tuple") {
            if let Some(&id) = self.symbols.types.get(&t.0) {
                self.bind_all(&mut sub, parameters(self.node(id)), &t.1, &t.0, true)?;
            }
        }
        Ok(sub)
    }

    /// Resolve a declared value type, validating nested arguments as each
    /// layer becomes concrete. A base is a constraint, not a value layout.
    pub fn ty(&self, d: &DataType, sub: &Sub) -> Res<Ty> {
        self.resolve(d, sub, 0, true, false)
    }

    /// Build a type pattern while indexing implementations. All declarations
    /// are visible here, but later implementations may still supply witnesses.
    pub fn pattern(&self, d: &DataType, sub: &Sub) -> Res<Ty> {
        self.resolve(d, sub, 0, false, true)
    }

    fn resolve(
        &self,
        d: &DataType,
        sub: &Sub,
        depth: usize,
        check: bool,
        allow_base: bool,
    ) -> Res<Ty> {
        if depth > 64 {
            return Err("Recursive type alias or excessive type nesting".into());
        }
        let raw = d.typename.split('[').next().unwrap();
        if let Some(ty) = sub.get(raw) {
            if d.template.is_some() {
                return Err(format!("{raw} is already bound"));
            }
            return Ok(ty.clone());
        }
        let ns = d
            .type_data
            .and_then(|id| self.node(id).context)
            .unwrap_or(NULL_NODE);
        let name = self.symbols.type_key(ns, raw)?;
        let nested = |item: &DataType| self.resolve(item, sub, depth + 1, check, false);
        let mut args = Vec::new();
        if matches!(name.as_str(), "tuple" | "fn") {
            let Some(id) = d.type_data else {
                return Ok(Ty::simple("void"));
            };
            let node = self.node(id);
            let func = node.as_functional_type();
            let entries = if let Some(f) = func {
                &f.params
            } else {
                &node.as_block().ok_or("Malformed tuple type")?.children
            };
            for &param in entries {
                args.push(nested(
                    self.node(param)
                        .type_operand
                        .as_ref()
                        .ok_or("Missing nested type")?,
                )?);
            }
            if let Some(f) = func {
                args.push(
                    f.return_type
                        .as_ref()
                        .map(nested)
                        .transpose()?
                        .unwrap_or_else(|| Ty::simple("void")),
                );
            }
        } else {
            let id = self
                .symbols
                .types
                .get(&name)
                .or_else(|| {
                    if allow_base {
                        self.symbols.bases.get(&name)
                    } else {
                        None
                    }
                })
                .ok_or_else(|| format!("Unknown type {name}"))?;
            let declaration = self.node(*id);
            if let Some(g) = &d.template {
                for child in &g.list {
                    args.push(nested(child)?);
                }
            }
            let mut local = Sub::new();
            if !matches!(declaration.value, AstValue::TypeAlias(_)) {
                local.insert("Self".into(), Ty(name.clone(), args.clone()));
            }
            self.bind_all(&mut local, parameters(declaration), &args, &name, check)?;
            if let Some(target) = &declaration.type_operand {
                return self.resolve(target, &local, depth + 1, check, allow_base);
            }
        }
        if name != "fn" && args.iter().any(|t| t.is("void") || t.is("Never")) {
            return Err(format!("Invalid element type in {name}"));
        }
        Ok(Ty(name, args))
    }
}

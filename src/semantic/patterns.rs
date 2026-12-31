//! Check enum patterns once using the declaration's tag order. A catch-all
//! covers only the remaining valid tags. Invalid native discriminants must
//! still take the backend's trap path.
use super::*;
use crate::resolver::access::Access;

/// One checked arm. Payload names and the whole-value binding are mutually
/// exclusive. A wildcard has neither and may cover multiple tags.
pub(crate) struct Arm {
    pub tags: Vec<usize>,
    pub bindings: Vec<NodeId>,
    pub whole: Option<NodeId>,
    pub expression: NodeId,
}

impl Semantics<'_> {
    /// Resolve variant names before considering a bare lowercase identifier
    /// as a binding. Keep misspelled constructors and qualified names errors.
    pub(crate) fn match_plan(
        &self,
        access: &Access,
        owner: &str,
        m: &LmkMatchBody,
    ) -> Res<Vec<Arm>> {
        let en = self
            .symbols
            .types
            .get(owner)
            .and_then(|&id| self.node(id).as_enum())
            .ok_or("Expected an enum")?;
        let variants: Vec<_> = en
            .children
            .children
            .iter()
            .filter_map(|&id| {
                let n = self.node(id);
                Some((n.id.as_str(), n.as_enum_variant()?.parameters.len()))
            })
            .collect();
        let mut used = vec![false; variants.len()];
        let mut arms = vec![];
        let mut caught = false;
        for (id, body) in &m.entries {
            let pattern = self.node(*id);
            let at = |msg: &str| {
                format!(
                    "{}:{}:{}: {msg}",
                    pattern.source, pattern.line, pattern.column
                )
            };
            if caught {
                return Err(at("Unreachable match arm after catch-all"));
            }
            let [expression] = body.children.as_slice() else {
                return Err(at("Expected a match expression arm"));
            };
            let mut arm = Arm {
                tags: vec![],
                bindings: vec![],
                whole: None,
                expression: *expression,
            };
            let p = if let Some(r) = pattern.as_property_reference() {
                let head = self.node(r.head.ok_or("Missing pattern owner")?);
                let name = head
                    .type_operand
                    .as_ref()
                    .map_or(head.id.as_str(), |d| d.typename.as_str());
                let key = if name == "Self" {
                    access.owner.clone()
                } else {
                    self.symbols.type_key(access.ns, name)?
                };
                if !r.is_static || key != owner {
                    return Err(at("Pattern belongs to a different enum"));
                }
                self.node(r.value.ok_or("Missing pattern")?)
            } else {
                pattern
            };
            if !matches!(p.kind, AstKind::Identifier | AstKind::FunctionCall) {
                return Err(at("Expected a variant, _ or a binding name"));
            }
            if let Some(tag) = variants.iter().position(|&(name, _)| name == p.id) {
                self.symbols.variant_access(self.a, access, owner, &p.id)?;
                if used[tag] {
                    return Err(at(&format!("Duplicate pattern {}", p.id)));
                }
                used[tag] = true;
                arm.tags.push(tag);
                let mut names = HashSet::new();
                for &arg in p.as_function_call().into_iter().flat_map(|c| &c.arguments) {
                    let wrapper = self.node(arg);
                    let binding = wrapper
                        .as_identifier()
                        .and_then(|a| a.tagged)
                        .ok_or("Missing pattern binding")?;
                    let n = self.node(binding);
                    if n.kind != AstKind::Identifier
                        || n.id == "this"
                        || wrapper.flags & FLAG_MUTABLE != 0
                    {
                        return Err(at("Expected an immutable payload name or _"));
                    }
                    if n.id != "_" && !names.insert(&n.id) {
                        return Err(at("Duplicate payload binding"));
                    }
                    arm.bindings.push(binding);
                }
                if arm.bindings.len() != variants[tag].1 {
                    return Err(at(&format!("Incorrect pattern arity for {}", p.id)));
                }
            } else if pattern.kind == AstKind::Identifier
                && p.id != "this"
                && (p.id.starts_with('_') || p.id.starts_with(char::is_lowercase))
            {
                arm.tags.extend((0..variants.len()).filter(|&i| !used[i]));
                if arm.tags.is_empty() {
                    return Err(at("Unreachable catch-all after exhaustive patterns"));
                }
                if p.id != "_" {
                    arm.whole = Some(*id);
                }
                caught = true;
            } else {
                return Err(at(&format!("Unknown pattern {} for {owner}", p.id)));
            }
            arms.push(arm);
        }
        if !caught && used.contains(&false) {
            let missing = variants
                .iter()
                .zip(used)
                .filter_map(|(&(name, _), seen)| (!seen).then_some(name))
                .collect::<Vec<_>>();
            let missing = missing.join(", ");
            return Err(format!(
                "Non-exhaustive match on {owner}. Missing variants: {missing}. Add the missing arms or a final _ => expression"
            ));
        }
        Ok(arms)
    }
}

impl Semantics<'_> {
    /// A generic body may never be specialized. A match on its receiver or an
    /// annotated parameter/local can still be checked without choosing type
    /// arguments. Respect shadowing and leave staged branches and inferred
    /// expressions to normal specialization.
    pub(crate) fn declared_matches(&self, root: NodeId) -> Vec<String> {
        let mut owners = BTreeMap::new();
        for ((owner, _), ids) in &self.symbols.functions {
            let generic = self
                .symbols
                .types
                .get(owner)
                .is_some_and(|&id| !parameters(self.node(id)).is_empty());
            for &id in ids {
                let n = self.node(id);
                let Some(f) = n.as_function() else { continue };
                if n.context
                    .is_some_and(|ns| ns != root && self.node(ns).id.starts_with("std::"))
                {
                    continue;
                }
                if generic
                    || f.generic_template.is_some()
                    || n.flags & FLAG_COMPTIME != 0
                    || f.params
                        .iter()
                        .any(|&p| self.node(p).flags & FLAG_COMPTIME != 0)
                {
                    owners.insert(id, owner.as_str());
                }
            }
        }
        let mut errors = vec![];
        for id in 0..self.a.len() {
            let n = self.node(id);
            let Some(m) = n.as_match_body() else { continue };
            let Some(subject) = m
                .conditional
                .map(|v| self.node(v))
                .filter(|v| v.kind == AstKind::Identifier)
            else {
                continue;
            };
            let mut parent = n.parent;
            let mut initializer = None;
            while let Some(at) = parent {
                let outer = self.node(at);
                if outer.as_conditional().is_some()
                    || outer.as_match_body().is_some()
                    || outer.parent == Some(at)
                {
                    break;
                }
                let Some(f) = outer.as_function() else {
                    // In `let x = match x { ... }` the new x is not visible yet.
                    if outer.as_variable().is_some() {
                        initializer = Some(at);
                    }
                    parent = outer.parent;
                    continue;
                };
                let Some(&owner) = owners.get(&at) else { break };
                let ns = outer.context.unwrap_or(root);
                let binding = f
                    .children
                    .children
                    .iter()
                    .rev()
                    .chain(f.params.iter())
                    .filter(|&&v| v < id && Some(v) != initializer)
                    .map(|&v| self.node(v))
                    .find(|v| v.id == subject.id && v.as_variable().is_some());
                let Some(binding) = binding else { break };
                let name = if subject.id == "this" {
                    "Self"
                } else {
                    let Some(ty) = binding.as_variable().and_then(|v| v.data_type.as_ref()) else {
                        break;
                    };
                    ty.typename.split('[').next().unwrap_or("")
                };
                let key = if name == "Self" {
                    owner.to_owned()
                } else {
                    // A parameter with the same spelling as an enum is symbolic.
                    if parameters(outer).iter().any(|d| d.typename == name)
                        || self.symbols.types.get(owner).is_some_and(|&v| {
                            parameters(self.node(v)).iter().any(|d| d.typename == name)
                        })
                    {
                        break;
                    }
                    let Ok(key) = self.symbols.type_key(ns, name) else {
                        break;
                    };
                    key
                };
                if self
                    .symbols
                    .types
                    .get(&key)
                    .is_some_and(|&v| self.node(v).as_enum().is_some())
                {
                    if let Err(msg) = self.match_plan(&Access::new(ns, owner), &key, m) {
                        errors.push(format!("{}:{}:{}: {msg}", n.source, n.line, n.column));
                    }
                }
                break;
            }
        }
        errors
    }
}

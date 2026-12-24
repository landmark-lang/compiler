//! Structural checks for base implementations. Check each requirement using
//! the concrete base arguments, before the emitter specializes any methods.
use crate::ast::*;
use std::collections::HashMap;

type Bindings = HashMap<String, String>;

/// Preserve nesting in the comparison key. In particular fn(T) and fn(U)
/// have the same top-level name but may have incompatible callback ABIs.
fn shape(a: &AstArena, d: &DataType, sub: &Bindings) -> String {
    let name = d.typename.split('[').next().unwrap();
    if let Some(v) = sub.get(name) {
        return v.clone();
    }
    let node = d.type_data.and_then(|id| a.get(id));
    let nested = |id: &NodeId| {
        a.get(*id)
            .and_then(|n| n.type_operand.as_ref())
            .map(|t| shape(a, t, sub))
            .unwrap_or_default()
    };
    if let Some(f) = node.and_then(AstNode::as_functional_type) {
        let args = f.params.iter().map(nested).collect::<Vec<_>>().join(",");
        let result = f
            .return_type
            .as_ref()
            .map(|t| shape(a, t, sub))
            .unwrap_or_default();
        return format!("fn({args})=>{result}");
    }
    if let Some(b) = node.and_then(AstNode::as_block) {
        return format!(
            "tuple({})",
            b.children.iter().map(nested).collect::<Vec<_>>().join(",")
        );
    }
    if let Some(g) = &d.template {
        let args = g
            .list
            .iter()
            .map(|t| shape(a, t, sub))
            .collect::<Vec<_>>()
            .join(",");
        return format!("{name}[{args}]");
    }
    name.into()
}

/// Method-local parameters can use different names in an implementation.
/// Number them by position so they cannot shadow the base substitutions.
fn signature(a: &AstArena, f: &LmkFunction, mut sub: Bindings) -> String {
    let generic = f
        .generic_template
        .as_ref()
        .map(|g| g.list.as_slice())
        .unwrap_or_default();
    for (i, p) in generic.iter().enumerate() {
        if let Some(n) = p.type_data.and_then(|id| a.get(id)) {
            sub.insert(n.id.clone(), format!("#{i}"));
        }
    }
    let params = f
        .params
        .iter()
        .map(|&id| {
            let n = a.get(id).unwrap();
            let ty = if n.id == "this" {
                "this".into()
            } else {
                n.as_variable()
                    .and_then(|p| p.data_type.as_ref())
                    .map(|d| shape(a, d, &sub))
                    .unwrap_or_default()
            };
            format!(
                "{}:{ty}",
                n.flags & (FLAG_MUTABLE | FLAG_REFERENCE | FLAG_COMPTIME)
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    let result = f
        .return_type
        .as_ref()
        .map(|t| shape(a, t, &sub))
        .unwrap_or_default();
    format!("{}({params})=>{result}", generic.len())
}

/// Require a matching implementation for every base method, including
/// overloads. Marker bases have no requirements beyond their type arity.
pub(super) fn validate(
    a: &AstArena,
    base: &LmkBase,
    imp: &LmkBaseImplementation,
) -> Result<(), String> {
    let owner = &imp
        .class
        .as_ref()
        .ok_or("Missing implementation owner")?
        .typename;
    let concrete = imp.base.as_ref().ok_or("Missing base")?;
    let params = base
        .generic_template
        .as_ref()
        .map(|g| g.list.as_slice())
        .unwrap_or_default();
    let args = concrete
        .template
        .as_ref()
        .map(|g| g.list.as_slice())
        .unwrap_or_default();
    if params.len() != args.len() {
        return Err(format!(
            "Base {} expects {} type arguments",
            base.identifier,
            params.len()
        ));
    }
    let receiver = Bindings::from([("Self".to_string(), owner.clone())]);
    let mut sub = receiver.clone();
    for (p, t) in params.iter().zip(args) {
        let key = a.get(p.type_data.ok_or("Missing base parameter")?).unwrap();
        sub.insert(key.id.clone(), shape(a, t, &receiver));
    }
    for &id in &base.children.children {
        let requirement = a.get(id).unwrap();
        let Some(f) = requirement.as_function() else {
            continue;
        };
        let expected = signature(a, f, sub.clone());
        let found = imp.children.children.iter().any(|&m| {
            let method = a.get(m).unwrap();
            method.id == requirement.id
                && method
                    .as_function()
                    .is_some_and(|f| signature(a, f, receiver.clone()) == expected)
        });
        if !found {
            return Err(format!(
                "{owner} must implement {}.{} with a matching signature",
                concrete.typename, requirement.id
            ));
        }
    }
    Ok(())
}

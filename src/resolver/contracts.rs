//! Check base requirements against the exact implementing method. Generic
//! names are local to a declaration. Normalize them by position, respecting
//! shadowing, receiver mutability, constraints and nested callback signatures.
use super::symbols::{attr, Symbols};
use crate::{
    ast::*,
    semantic::{parameters, Implementation, Semantics, Sub, Ty},
};

type Res<T> = Result<T, String>;

/// Return and constraint information are part of contract compatibility even
/// when they do not distinguish two ordinary calls.
#[derive(Debug, PartialEq, Eq, Clone, Hash)]
pub(super) struct Shape {
    pub params: Vec<(u32, Ty)>,
    pub filters: Vec<(bool, Vec<Ty>)>,
    pub result: Ty,
}

pub(super) fn signature(ctx: Semantics<'_>, n: &AstNode, mut sub: Sub) -> Res<Shape> {
    let f = n.as_function().ok_or("Missing method")?;
    let params = parameters(n);
    let variables = (0..params.len())
        .map(|i| Ty::simple(&format!("$method{i}")))
        .collect::<Vec<_>>();
    ctx.bind_all(&mut sub, params, &variables, &n.id, false)?;
    let mut filters = vec![];
    for p in params {
        let g = ctx.node(p.type_data.unwrap()).as_generic_type().unwrap();
        let mut expected = vec![];
        for &filter in &g.filters {
            expected.push(
                ctx.pattern(
                    ctx.node(filter)
                        .type_operand
                        .as_ref()
                        .ok_or("Missing filter")?,
                    &sub,
                )?,
            );
        }
        filters.push((g.disallow, expected));
    }
    let params = f
        .params
        .iter()
        .map(|&id| {
            let node = ctx.node(id);
            let ty = if node.id == "this" {
                Ty::simple("this")
            } else {
                let ty = node
                    .as_variable()
                    .and_then(|v| v.data_type.as_ref())
                    .ok_or("Untyped parameter")?;
                ctx.pattern(ty, &sub)?
            };
            Ok((
                node.flags & (FLAG_MUTABLE | FLAG_REFERENCE | FLAG_COMPTIME),
                ty,
            ))
        })
        .collect::<Res<_>>()?;
    let result = ctx.pattern(f.return_type.as_ref().ok_or("Missing method return")?, &sub)?;
    Ok(Shape {
        params,
        filters,
        result,
    })
}

/// A bare generic owner in an implementation covers all instantiations.
/// Explicit owners restrict member lookup to matching concrete arguments.
pub(super) fn receiver(
    ctx: Semantics<'_>,
    name: &str,
    id: NodeId,
    target: Option<&DataType>,
) -> Res<(Ty, Sub)> {
    let decl = ctx.node(ctx.symbols.types[name]);
    let params = parameters(decl);
    let args = (0..params.len())
        .map(|i| Ty::simple(&format!("$owner{id}_{i}")))
        .collect::<Vec<_>>();
    let mut sub = Sub::new();
    ctx.bind_all(&mut sub, params, &args, name, false)?;
    let owner = if let Some(t) = target.filter(|t| t.template.is_some()) {
        let owner = ctx.pattern(t, &sub)?;
        ctx.bind_all(&mut sub, params, &owner.1, name, false)?;
        owner
    } else {
        Ty(name.into(), args)
    };
    sub.insert("Self".into(), owner.clone());
    Ok((owner, sub))
}

/// Pair an implementation with its base after all modules have been indexed.
/// Key inherited attributes by method identity. A same-named overload that
/// does not satisfy this requirement must never acquire its operator.
pub(super) fn validate(
    a: &AstArena,
    symbols: &mut Symbols,
    owner_name: &str,
    id: NodeId,
) -> Res<()> {
    let ctx = Semantics { a, symbols };
    let n = a.get(id).unwrap();
    let imp = n.as_base_implementation().unwrap();
    let (owner, method_sub) = receiver(ctx, owner_name, id, imp.class.as_ref())?;
    let mut inherited = vec![];
    let mut implementation = None;
    if let Some(concrete) = &imp.base {
        let base = ctx.pattern(concrete, &method_sub)?;
        let key = symbols
            .bases
            .get(&base.0)
            .ok_or_else(|| format!("Unknown base {}", base.0))?;
        let decl = ctx.node(*key);
        let mut required = Sub::from([("Self".into(), owner.clone())]);
        ctx.bind_all(&mut required, parameters(decl), &base.1, &base.0, false)?;
        let entry = Implementation {
            id,
            owner: owner.clone(),
            base,
        };
        if let Some(previous) = symbols
            .implementations
            .iter()
            .find(|old| old.overlaps(&entry))
        {
            let first = ctx.node(previous.id);
            return Err(format!(
                "Overlapping implementation of {} for {} (first at {}:{})",
                concrete.typename, owner_name, first.source, first.line
            ));
        }
        for &req_id in &decl.as_base().unwrap().children.children {
            let req = ctx.node(req_id);
            if req.as_function().is_none() {
                continue;
            }
            let shape = signature(ctx, req, required.clone())?;
            let mut found = None;
            for &method in &imp.children.children {
                let actual = ctx.node(method);
                if actual.id != req.id || signature(ctx, actual, method_sub.clone())? != shape {
                    continue;
                }
                // A generic caller relies on the base's safety contract.
                // In particular, destruction occurs without an explicit call.
                if (req.flags ^ actual.flags) & FLAG_UNSAFE != 0 {
                    return Err(format!(
                        "Implementation of {}.{} must match its unsafe contract",
                        concrete.typename, req.id
                    ));
                }
                if found.replace(method).is_some() {
                    return Err(format!(
                        "Duplicate implementation of {}.{}",
                        concrete.typename, req.id
                    ));
                }
                // A library-wide requirement cannot be implemented by a
                // namespace-only method or restricted to a different package.
                let library_contract = (req.scope | decl.scope) & SCOPE_LIBRARY != 0;
                let same_library = req
                    .context
                    .zip(actual.context)
                    .is_some_and(|(a, b)| symbols.same_library(a, b));
                if req.scope & (SCOPE_CLASSIFIED | SCOPE_INTERNAL) == 0
                    && (actual.scope & (SCOPE_EXCLUSIVE | SCOPE_CLASSIFIED | SCOPE_INTERNAL) != 0
                        || actual.scope & SCOPE_LIBRARY != 0
                            && (!library_contract || !same_library))
                {
                    return Err(format!(
                        "Implementation of {}.{} reduces visibility",
                        concrete.typename, req.id
                    ));
                }
                if let Some(op) = attr(req, "operator") {
                    inherited.push((method, op.to_owned()));
                }
            }
            if found.is_none() {
                return Err(format!(
                    "{owner_name} must implement {}.{} with a matching signature",
                    concrete.typename, req.id
                ));
            }
        }
        implementation = Some(entry);
    }
    if let Some(base) = implementation {
        symbols.implementations.push(base);
    }
    for &method in &imp.children.children {
        symbols.method_owners.insert(method, owner.clone());
    }
    symbols.inherited.extend(inherited);
    Ok(())
}

/// Validate generic headers even when the program never specializes them.
/// This is deliberately a second pass. A concrete argument may satisfy a
/// filter through an implementation in a subsequently imported module.
pub(super) fn headers(a: &AstArena, symbols: &Symbols) -> Res<()> {
    let ctx = Semantics { a, symbols };
    let mut entries: Vec<_> = symbols.types.iter().chain(&symbols.bases).collect();
    entries.sort_by_key(|(_, id)| **id);
    for (name, &id) in entries {
        let node = ctx.node(id);
        let params = parameters(node);
        let args = (0..params.len())
            .map(|i| Ty::simple(&format!("$decl{id}_{i}")))
            .collect::<Vec<_>>();
        let mut sub = Sub::from([("Self".into(), Ty(name.clone(), args.clone()))]);
        ctx.bind_all(&mut sub, params, &args, name, true)
            .map_err(|msg| format!("{}:{}:{}: {msg}", node.source, node.line, node.column))?;
        if let Some(base) = node.as_base() {
            for &item in &base.children.children {
                let member = ctx.node(item);
                if member.as_function().is_some() {
                    let shape = signature(ctx, member, sub.clone()).map_err(|msg| {
                        format!("{}:{}:{}: {msg}", member.source, member.line, member.column)
                    })?;
                    if let Some(op) = attr(member, "operator") {
                        super::operators::validate(a, member, op, &shape).map_err(|msg| {
                            format!("{}:{}:{}: {msg}", member.source, member.line, member.column)
                        })?;
                    }
                }
            }
        }
    }
    for imp in &symbols.implementations {
        let mut sub = ctx.owner(&imp.owner)?;
        let decl = ctx.node(symbols.bases[&imp.base.0]);
        ctx.bind_all(&mut sub, parameters(decl), &imp.base.1, &imp.base.0, true)
            .map_err(|msg| {
                let n = ctx.node(imp.id);
                format!("{}:{}:{}: {msg}", n.source, n.line, n.column)
            })?;
    }
    Ok(())
}

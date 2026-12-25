//! Operator attributes attach to declarations. Index a base requirement once,
//! when its implementing method is known. Overloads with the same source name
//! stay independent, including methods that have no operator attribute.
use super::{
    contracts::{self, Shape},
    symbols::{attr, Symbols},
};
use crate::{
    ast::*,
    semantic::{Semantics, Sub, Ty},
};

type Res<T> = Result<T, String>;

/// Check the protocol before installing a candidate. A comparison is always
/// boolean. An indexed write passes the key and replacement separately.
pub(super) fn validate(a: &AstArena, n: &AstNode, op: &str, shape: &Shape) -> Res<usize> {
    let f = n.as_function().ok_or("An operator must be a method")?;
    let arity = match op {
        "-" if f.params.len() == 1 => 1,
        "!" | "as" => 1,
        "[]=" => 3,
        "+" | "-" | "*" | "/" | "/~" | "%" | "==" | "!=" | "<" | ">" | "<=" | ">=" | "&" | "|"
        | "^" | "<<" | ">>" | "[]" | "=" | "+=" | "-=" | "*=" | "/=" | "%=" => 2,
        _ => return Err(format!("Unknown or reserved operator {op}")),
    };
    if f.params.len() != arity || a.get(f.params[0]).unwrap().id != "this" {
        return Err(format!("Invalid receiver or arity for #operator({op})"));
    }
    let write = matches!(op, "=" | "+=" | "-=" | "*=" | "/=" | "%=" | "[]=");
    if write && a.get(f.params[0]).unwrap().flags & FLAG_MUTABLE == 0 {
        return Err(format!("Operator {op} requires mut this"));
    }
    if matches!(op, "==" | "!=" | "<" | ">" | "<=" | ">=" | "!") && !shape.result.is("boolean") {
        return Err(format!("Operator {op} must return boolean"));
    }
    if !write && shape.result.is("void") {
        return Err(format!("Operator {op} must return a value"));
    }
    Ok(arity)
}

impl Symbols {
    /// A concrete owner specialization can narrow a method independently of
    /// its operands. Use the same symbolic owner when comparing signatures
    /// from separate implementation blocks.
    fn operator_shape(&self, a: &AstArena, owner: &str, id: NodeId) -> Res<(Ty, Shape)> {
        let ctx = Semantics { a, symbols: self };
        let (mut ty, mut sub) = contracts::receiver(ctx, owner, 0, None)?;
        if let Some(pattern) = self.method_owners.get(&id) {
            let mut bindings = Sub::new();
            if pattern.accepts(&ty, &mut bindings) {
                // The blanket implementation already has canonical parameters.
            } else {
                ty = pattern.clone();
                sub = ctx.owner(&ty)?;
            }
        }
        Ok((ty, contracts::signature(ctx, ctx.node(id), sub)?))
    }

    pub(super) fn register_operator(&mut self, a: &AstArena, owner: &str, id: NodeId) -> Res<()> {
        let n = a.get(id).unwrap();
        let own = attr(n, "operator");
        let base = self.inherited.get(&id).map(String::as_str);
        if let (Some(explicit), Some(required)) = (own, base) {
            if explicit != required {
                return Err(format!(
                    "Conflicting operator {explicit} on {owner}.{}: base requires {required}",
                    n.id
                ));
            }
        }
        let Some(op) = own.or(base) else {
            return Ok(());
        };
        if owner.is_empty() {
            return Err("An operator requires a receiver".into());
        }
        let (ty, shape) = self.operator_shape(a, owner, id)?;
        let arity = validate(a, n, op, &shape)?;
        let key = (owner.to_string(), op.to_owned(), arity);
        for &previous in self.operators.get(&key).into_iter().flatten() {
            let (other, signature) = self.operator_shape(a, owner, previous)?;
            if ty == other
                && shape
                    .params
                    .iter()
                    .skip(1)
                    .eq(signature.params.iter().skip(1))
                && shape.filters == signature.filters
                && (op != "as" || shape.result == signature.result)
            {
                let first = a.get(previous).unwrap();
                return Err(format!(
                    "Conflicting operator {op} on {owner} (first at {}:{})",
                    first.source, first.line
                ));
            }
        }
        self.operators.entry(key).or_default().push(id);
        Ok(())
    }

    /// Test only the operator family here. Final selection also depends on
    /// concrete operands and, for conversions, on the requested destination.
    pub fn has_operator(&self, owner: &Ty, token: &str, arity: usize) -> bool {
        self.operators
            .get(&(owner.0.clone(), token.into(), arity))
            .is_some_and(|ids| ids.iter().any(|&i| self.applicable(i, owner)))
    }
}

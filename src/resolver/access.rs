//! Access depends on the lexical caller, including when the call runs during
//! compilation. Never grant private access just because a receiver has the
//! desired type or was obtained through a reference.
use super::symbols::Symbols;
use crate::ast::*;

/// A method and its nested closures share a lexical owner. Free functions
/// start a new scope even when invoked from inside a privileged method.
#[derive(Clone, Debug)]
pub struct Access {
    pub ns: NodeId,
    pub owner: String,
}

impl Access {
    pub fn new(ns: NodeId, owner: &str) -> Self {
        Self {
            ns,
            owner: owner.into(),
        }
    }

    /// Share visibility rules with partial editor snapshots which only
    /// have lexical owners and module identities, not a complete AST.
    pub fn denied(
        scope: u32,
        same_module: bool,
        same_library: bool,
        same_type: bool,
    ) -> Option<&'static str> {
        if scope & SCOPE_INTERNAL != 0 && !same_module {
            Some("internal")
        } else if scope & SCOPE_LIBRARY != 0 && !same_library {
            Some("__library__")
        } else if scope & SCOPE_EXCLUSIVE != 0 && !(same_type && same_module) {
            Some("exclusive")
        } else if scope & SCOPE_CLASSIFIED != 0 && !same_type {
            Some("classified")
        } else {
            None
        }
    }

    /// Namespace and member visibility are independent. In particular,
    /// 'internal public' makes a method public within its own module.
    pub fn check(
        &self,
        symbols: &Symbols,
        declaration: &AstNode,
        owner: &str,
    ) -> Result<(), String> {
        let same_module = declaration.context == Some(self.ns);
        let same_type = !owner.is_empty() && self.owner == owner;
        // An extension method may be declared separately from a restricted
        // type. Receiving a value by inference cannot widen its visibility.
        if !owner.is_empty() {
            symbols.check_type_access(self.ns, owner, owner)?;
        }
        let same_library = declaration.scope & SCOPE_LIBRARY == 0
            || declaration
                .context
                .is_some_and(|module| symbols.same_library(self.ns, module));
        let Some(denied) = Self::denied(declaration.scope, same_module, same_library, same_type)
        else {
            return Ok(());
        };
        let prefix = if owner.is_empty() {
            String::new()
        } else {
            format!("{owner}.")
        };
        Err(format!(
            "Cannot access {denied} {prefix}{} (declared at {}:{}:{})",
            declaration.id, declaration.source, declaration.line, declaration.column
        ))
    }
}

impl Symbols {
    /// Validate source-level field access separately from layout generation.
    /// The layout always includes private fields. A field declared final is
    /// writable only as part of construction, never as an assignable place.
    pub fn field_access(
        &self,
        a: &AstArena,
        access: &Access,
        owner: &str,
        name: &str,
    ) -> Result<bool, String> {
        if owner == "tuple" {
            return Ok(true);
        }
        let field = self
            .types
            .get(owner)
            .and_then(|&id| a.get(id)?.as_class())
            .and_then(|c| {
                c.children
                    .children
                    .iter()
                    .filter_map(|&id| a.get(id))
                    .find(|n| n.id == name && n.as_variable().is_some())
            })
            .ok_or_else(|| format!("Unknown field {owner}.{name}"))?;
        access.check(self, field, owner)?;
        Ok(field.flags & FLAG_FINAL == 0)
    }

    pub fn variant_access(
        &self,
        a: &AstArena,
        access: &Access,
        owner: &str,
        name: &str,
    ) -> Result<(), String> {
        if let Some(variant) = self
            .types
            .get(owner)
            .and_then(|&id| a.get(id)?.as_enum())
            .and_then(|e| {
                e.children
                    .children
                    .iter()
                    .filter_map(|&id| a.get(id))
                    .find(|n| n.id == name && n.as_enum_variant().is_some())
            })
        {
            access.check(self, variant, owner)?;
        }
        Ok(())
    }

    /// An import alias still refers to the same global storage and obeys the
    /// same namespace visibility as an unqualified import.
    pub fn global_access(
        &self,
        a: &AstArena,
        ns: NodeId,
        module: NodeId,
        name: &str,
    ) -> Result<(), String> {
        if let Some(decl) = self
            .globals
            .iter()
            .filter_map(|&i| a.get(i))
            .find(|n| n.context == Some(module) && n.id == name)
        {
            Access::new(ns, "").check(self, decl, "")?;
        }
        Ok(())
    }
}

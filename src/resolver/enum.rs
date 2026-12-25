use super::LmkAstResolver;
use crate::ast::{AstKind, NodeId};

impl LmkAstResolver {
    pub fn resolve_enum_variant(&mut self, ast: NodeId) {
        let dt = {
            let arena = self.arena.read().ok();
            arena.and_then(|a| {
                let node = a.get(ast)?;
                let variant = node.as_enum_variant()?;
                variant.data_type.clone()
            })
        };
        let params = {
            let arena = self.arena.read().ok();
            arena
                .and_then(|a| {
                    let node = a.get(ast)?;
                    let variant = node.as_enum_variant()?;
                    Some(variant.parameters.clone())
                })
                .unwrap_or_default()
        };

        if let Some(ref data_type) = dt {
            self.resolve_type(data_type);
        }

        for param in &params {
            self.resolve_type(param);
        }
    }

    pub fn resolve_enum(&mut self, ast: NodeId) {
        if self.is_resolved(ast) {
            return;
        }

        self.push_context_for_ast(ast);

        let children = self.get_enum_children(ast).unwrap_or_default();

        for child in children {
            match self.get_kind(child) {
                Some(AstKind::EnumVariant) => {
                    self.resolve_enum_variant(child);
                }
                Some(AstKind::VariableDeclaration) => {
                    self.resolve_variable_declaration(child);
                }
                Some(AstKind::FunctionDeclaration) => {
                    self.resolve_function_declaration(child);
                }
                _ => {}
            }
        }

        self.set_resolved(ast);
        self.pop_context();
    }
}

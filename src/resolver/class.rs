use super::LmkAstResolver;
use crate::ast::{AstKind, NodeId};

impl LmkAstResolver {
    pub fn resolve_class(&mut self, ast: NodeId) {
        if self.is_resolved(ast) {
            return;
        }

        self.push_context_for_ast(ast);

        let children = self.get_class_children(ast).unwrap_or_default();

        for &child in &children {
            match self.get_kind(child) {
                Some(AstKind::FunctionDeclaration) => {
                    self.resolve_function_declaration(child);
                    if let Some(ctx) = self.current_context_mut() {
                        ctx.add_function(child);
                    }
                }
                Some(AstKind::VariableDeclaration) => {
                    self.resolve_variable_declaration(child);
                    if let Some(ctx) = self.current_context_mut() {
                        ctx.add_value(child);
                    }
                }
                _ => {}
            }
        }

        self.set_resolved(ast);
        self.pop_context();
    }
}

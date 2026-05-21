use super::LmkAstResolver;
use crate::ast::{AstKind, DirectiveKind, NodeId};

impl LmkAstResolver {
    pub fn resolve_statement(&mut self, ast: NodeId) {
        let kind = self.get_kind(ast);

        match kind {
            Some(AstKind::If | AstKind::When | AstKind::While) => {
                let (condition, branch) = self.get_conditional(ast).unwrap_or((None, None));
                let children = self.get_conditional_children(ast).unwrap_or_default();

                if let Some(cond) = condition {
                    self.resolve_expression(cond);
                }

                for &child in &children {
                    self.resolve_statement(child);
                }

                if let Some(br) = branch {
                    self.resolve_statement(br);
                }
            }

            Some(AstKind::Else | AstKind::Forever) => {
                let children = if kind == Some(AstKind::Forever) {
                    self.get_conditional_children(ast).unwrap_or_default()
                } else {
                    self.get_block_children(ast).unwrap_or_default()
                };
                for &child in &children {
                    self.resolve_statement(child);
                }
            }

            Some(AstKind::VariableDeclaration) => {
                self.resolve_variable_declaration(ast);
            }

            Some(AstKind::Directive) => {
                if self.get_directive_kind(ast) == Some(DirectiveKind::Return) {
                    self.resolve_return(ast);
                }
            }

            _ => {
                self.resolve_expression(ast);
            }
        }
    }

    pub fn resolve_return(&mut self, ast: NodeId) {
        if let Some(Some(arg)) = self.get_directive_arg1(ast) {
            self.resolve_expression(arg);
        }
    }

    pub fn resolve_variable_declaration(&mut self, ast: NodeId) {
        let (data_type, initial_value) = match self.get_variable_data(ast) {
            Some(d) => d,
            None => return,
        };

        if let Some(ref dt) = data_type {
            self.resolve_type(dt);
        }

        if let Some(init_val) = initial_value {
            let init_kind = self.get_kind(init_val);

            match init_kind {
                Some(AstKind::Namespace) => {
                    self.resolve_namespace(init_val);
                }
                Some(AstKind::FunctionDeclaration) => {
                    self.resolve_value_function(init_val);
                }
                _ => {
                    self.resolve_expression(init_val);
                }
            }

            if data_type.is_none() {
                let rhs_dt = self.get_data_type(init_val);
                if let Some(rhs) = rhs_dt {
                    if let Ok(mut arena) = self.arena.write() {
                        if let Some(node) = arena.get_mut(ast) {
                            if let Some(var) = node.as_variable_mut() {
                                var.data_type = Some(rhs);
                            }
                        }
                    }
                }
            } else if let Some(ref dt) = data_type {
                let rhs_dt = self.get_data_type(init_val);
                if let Some(ref rhs) = rhs_dt {
                    if dt.typename != rhs.typename {
                        self.emit_error(
                            "RES-VAR-001",
                            format!(
                                "Invalid assignment. Expected a value of type '{}' but found '{}'.",
                                dt.typename, rhs.typename
                            ),
                            ast,
                        );
                    }
                }
            }
        }
    }
}

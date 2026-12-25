use super::LmkAstResolver;
use crate::ast::{AstKind, NodeId};

impl LmkAstResolver {
    pub fn preprocess(&mut self) {
        // Collect all namespace IDs
        let namespaces: Vec<NodeId> = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return,
            };
            let mut result = Vec::new();
            for i in 0..arena.len() {
                if let Some(node) = arena.get(i) {
                    if node.kind == AstKind::Namespace {
                        result.push(i);
                    }
                }
            }
            result
        };

        for ns in namespaces {
            if self.is_namespace_preprocessed(ns) {
                continue;
            }
            self.current_namespace = Some(ns);
            self.preprocess_namespace(ns);
        }
    }

    pub fn preprocess_namespace(&mut self, ast: NodeId) {
        if self.is_namespace_preprocessed(ast) {
            return;
        }

        self.push_context_for_ast(ast);

        let children = self.get_ns_children(ast).unwrap_or_default();
        let imports = self.get_ns_imports(ast).unwrap_or_default();

        for &child in &children {
            match self.get_kind(child) {
                Some(AstKind::BaseImplementation) => {
                    self.resolve_base_implementation(child);
                }
                Some(AstKind::Namespace) => {
                    self.preprocess_namespace(child);
                }
                Some(AstKind::VariableDeclaration) => {
                    let init_val = {
                        let arena = self.arena.read().ok();
                        arena.and_then(|a| {
                            a.get(child)
                                .and_then(|n| n.as_variable())
                                .and_then(|v| v.initial_value)
                        })
                    };
                    if let Some(init_val) = init_val {
                        if self.get_kind(init_val) == Some(AstKind::Namespace) {
                            self.resolve_namespace(init_val);
                        }
                    }
                }
                _ => {}
            }
        }

        for &imp in &imports {
            self.preprocess_namespace(imp);
        }

        self.mark_namespace_preprocessed(ast);
        self.pop_context();
    }

    pub fn resolve_base_implementation(&mut self, ast: NodeId) {
        if self.is_resolved(ast) {
            return;
        }

        // Check if computed
        let (class_dt, base_dt, children, computed) = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return,
            };
            let node = match arena.get(ast) {
                Some(n) => n,
                None => return,
            };
            let impl_data = match node.as_base_implementation() {
                Some(d) => d,
                None => return,
            };
            (
                impl_data.class.clone(),
                impl_data.base.clone(),
                impl_data.children.children.clone(),
                impl_data.computed,
            )
        };

        if computed {
            self.set_resolved(ast);
            return;
        }

        let Some(class_dt) = class_dt else {
            self.emit_error(
                "RES-BASEIMPL-001",
                "Base implementation does not have a valid implementation class".to_owned(),
                ast,
            );
            self.set_resolved(ast);
            return;
        };

        let base_dt = match base_dt {
            Some(dt) => dt,
            None => {
                self.emit_error(
                    "RES-BASEIMPL-002",
                    "Base implementation does not have a valid base type".to_owned(),
                    ast,
                );
                self.set_resolved(ast);
                return;
            }
        };

        self.resolve_type(&class_dt);
        self.resolve_type(&base_dt);

        // Mark as computed
        if let Ok(mut arena) = self.arena.write() {
            if let Some(node) = arena.get_mut(ast) {
                if let Some(impl_data) = node.as_base_implementation_mut() {
                    impl_data.computed = true;
                }
            }
        }

        // Resolve children and add to the resolved class
        for &child in &children {
            match self.get_kind(child) {
                Some(AstKind::VariableDeclaration) => {
                    self.resolve_variable_declaration(child);
                }
                Some(AstKind::FunctionDeclaration) => {
                    self.resolve_function_declaration(child);
                }
                _ => {}
            }

            if let Some(ref cd) = class_dt.type_data {
                if let Ok(mut arena) = self.arena.write() {
                    if let Some(class_node) = arena.get_mut(*cd) {
                        if let Some(class_data) = class_node.as_class_mut() {
                            class_data.children.children.push(child);
                        }
                    }
                }
            }
        }

        self.set_resolved(ast);
    }
}

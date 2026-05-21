use super::LmkAstResolver;
use crate::ast::{FunctionId, NodeId, FLAG_EXTERNAL, FLAG_MUTABLE, FLAG_REFERENCE, SCOPE_LOCAL};

impl LmkAstResolver {
    pub fn resolve_function_declaration(&mut self, ast: NodeId) {
        if self.is_resolved(ast) {
            return;
        }

        self.push_context_for_ast(ast);

        // Resolve generic template if present
        if let Some(Some(gt)) = self.get_fn_generic_template(ast) {
            self.resolve_generic_template(&gt.list);
        }

        // Resolve return type
        if let Some(Some(ref rt)) = self.get_fn_return_type(ast) {
            self.resolve_type(rt);
        }

        // Build function signature
        let mut new_sig = String::from("fn(");
        let params = self.get_fn_params(ast).unwrap_or_default();
        let id = self.get_id(ast).unwrap_or_default();

        for (i, &param_id) in params.iter().enumerate() {
            let is_mut = self.get_flags(param_id).map(|f| f & FLAG_MUTABLE != 0).unwrap_or(false);
            if is_mut {
                new_sig.push_str("mut ");
            }

            self.resolve_variable_declaration(param_id);

            let dt = self.get_data_type(param_id);
            if let Some(ref data_type) = dt {
                new_sig.push_str(&data_type.typename);
            } else {
                new_sig.push_str("unknown");
            }

            if i != params.len() - 1 {
                new_sig.push_str(", ");
            }
        }
        new_sig.push(')');

        // Update function identifier
        if let Ok(mut arena) = self.arena.write() {
            if let Some(node) = arena.get_mut(ast) {
                if let Some(f) = node.as_function_mut() {
                    if let Some(ref mut ident) = f.identifier {
                        ident.tag.clone_from(&id);
                        ident.signature.clone_from(&new_sig);
                    }
                }
            }
        }

        // If foreign function, skip body
        let is_external = self.get_flags(ast).map(|f| f & FLAG_EXTERNAL != 0).unwrap_or(false);
        if is_external {
            self.pop_context();
            self.set_resolved(ast);
            return;
        }

        // Resolve function body statements
        let children = self.get_fn_children(ast).unwrap_or_default();
        for &child in &children {
            self.resolve_statement(child);
        }

        self.pop_context();
        self.set_resolved(ast);
    }

    pub fn fix_function_call(&mut self, ast: NodeId) {
        let (_, fn_id_opt, args) = match self.get_function_call_data(ast) {
            Some(d) => d,
            None => return,
        };

        let Some(mut fn_id) = fn_id_opt else { return };

        fn_id.signature = "fn(".to_owned();

        for (i, &arg) in args.iter().enumerate() {
            let mut mutable = false;
            let mut reference = false;
            if let Some(flags) = self.get_flags(arg) {
                mutable = flags & FLAG_MUTABLE != 0;
                reference = flags & FLAG_REFERENCE != 0;
            }

            self.resolve_expression(arg);

            let mut dt = self.get_data_type(arg);
            if let Some(ref mut data_type) = dt {
                if reference {
                    data_type.typename = format!("&{}", data_type.typename);
                }
                if mutable {
                    data_type.typename = format!("mut {}", data_type.typename);
                }
                fn_id.signature.push_str(&data_type.typename);
            } else {
                fn_id.signature.push_str("unknown");
            }

            if i != args.len() - 1 {
                fn_id.signature.push_str(", ");
            }
        }

        fn_id.signature.push(')');

        if let Ok(mut arena) = self.arena.write() {
            if let Some(node) = arena.get_mut(ast) {
                if let Some(call) = node.as_function_call_mut() {
                    call.function_identifier = Some(fn_id);
                }
            }
        }
    }

    pub fn resolve_function_call(&mut self, ast: NodeId) {
        if self.is_resolved(ast) {
            return;
        }

        self.fix_function_call(ast);

        let (tag, sig) = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return,
            };
            match arena.get(ast)
                .and_then(|n| n.as_function_call())
                .and_then(|call| call.function_identifier.as_ref())
                .map(|id| (id.tag.clone(), id.signature.clone()))
            {
                Some(v) => v,
                None => return,
            }
        };

        let fn_id = FunctionId {
            tag: tag.clone(),
            signature: sig.clone(),
            ..Default::default()
        };

        // Search in scope
        let parent = self.get_parent_with_children(ast);
        let found = parent.and_then(|p| self.get_child(p, &tag, true));

        if let Some(found) = found {
            if let Some(matched) = self.match_pure_function(found, &fn_id) {
                let rt = self.get_fn_return_type(matched).unwrap_or(None);
                if let Ok(mut arena) = self.arena.write() {
                    if let Some(node) = arena.get_mut(ast) {
                        if let Some(call) = node.as_function_call_mut() {
                            call.tagged = Some(matched);
                            call.data_type = rt;
                        }
                    }
                }
                self.set_resolved(ast);
                return;
            }

            if let Some(matched) = self.match_variadic_function(found, &fn_id) {
                if let Ok(mut arena) = self.arena.write() {
                    if let Some(node) = arena.get_mut(ast) {
                        if let Some(call) = node.as_function_call_mut() {
                            call.tagged = Some(matched);
                        }
                    }
                }
                self.match_variadic_set_dt(ast, matched);
                self.set_resolved(ast);
                return;
            }
        }

        // Search in namespace
        if let Some(ctx) = self.current_context() {
            let ns_ast = match ctx.ast {
                Some(a) => a,
                None => return,
            };
            if let Some(ns_id) = self.get_namespace(ns_ast) {
                if let Some(matched) = self.match_function_in_namespace(ns_id, &fn_id) {
                    let scope = self.get_scope(matched).unwrap_or(0);
                    let kind = self.get_kind(matched);
                    if kind == Some(crate::ast::AstKind::VariableDeclaration)
                        || kind == Some(crate::ast::AstKind::Identifier)
                        || scope & SCOPE_LOCAL != 0
                    {
                        self.match_variadic_set_dt(ast, matched);
                    } else {
                        let rt = self.get_fn_return_type(matched).unwrap_or(None);
                        if let Ok(mut arena) = self.arena.write() {
                            if let Some(node) = arena.get_mut(ast) {
                                if let Some(call) = node.as_function_call_mut() {
                                    call.tagged = Some(matched);
                                    call.data_type = rt;
                                }
                            }
                        }
                    }
                    self.set_resolved(ast);
                    return;
                }
            }
        }

        self.emit_error(
            "RES-FCALL-001",
            format!("Unresolved function call '{} {}'", tag, sig),
            ast,
        );
    }

    fn match_variadic_set_dt(&self, ast: NodeId, matched: NodeId) {
        let dt = self.get_data_type(matched);
        if let Some(ref data_type) = dt {
            if let Some(type_data) = data_type.type_data {
                if let Ok(arena) = self.arena.read() {
                    if let Some(type_node) = arena.get(type_data) {
                        if let Some(ft) = type_node.as_functional_type() {
                            if let Ok(mut arena) = self.arena.write() {
                                if let Some(node) = arena.get_mut(ast) {
                                    if let Some(call) = node.as_function_call_mut() {
                                        call.data_type = ft.return_type.clone();
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

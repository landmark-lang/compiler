use super::LmkAstResolver;
use crate::ast::{
    AstKind, DataType, FunctionId, GenericTemplate, NodeId, ValueType, FLAG_EXTERNAL, FLAG_MUTABLE,
    FLAG_REFERENCE, SCOPE_LOCAL,
};

impl LmkAstResolver {
    pub fn resolve_function_declaration(&mut self, ast: NodeId) {
        if self.is_resolved(ast) {
            return;
        }

        self.push_context_for_ast(ast);

        if let Some(Some(gt)) = self.get_fn_generic_template(ast) {
            self.resolve_generic_template(&gt.list);
        }

        if let Some(Some(ref rt)) = self.get_fn_return_type(ast) {
            self.resolve_type(rt);
        }

        let mut new_sig = String::from("fn(");
        let params = self.get_fn_params(ast).unwrap_or_default();
        let id = self.get_id(ast).unwrap_or_default();

        for (i, &param_id) in params.iter().enumerate() {
            let is_mut = self
                .get_flags(param_id)
                .map(|f| f & FLAG_MUTABLE != 0)
                .unwrap_or(false);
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

        let is_external = self
            .get_flags(ast)
            .map(|f| f & FLAG_EXTERNAL != 0)
            .unwrap_or(false);
        if is_external {
            self.pop_context();
            self.set_resolved(ast);
            return;
        }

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

    // ── Generic-aware function call resolution ────────────────────────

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
            match arena
                .get(ast)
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

        // Collect resolved argument types for generic inference.
        // PRESERVES alignment with declaration params — unresolvable args
        // get an Unknown sentinel so zip-based inference stays in sync.
        let arg_types: Vec<DataType> = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return,
            };
            let call = match arena.get(ast).and_then(|n| n.as_function_call()) {
                Some(c) => c,
                None => return,
            };
            call.arguments
                .iter()
                .map(|&arg_id| {
                    self.get_data_type(arg_id).unwrap_or_else(|| DataType {
                        type_data: None,
                        typename: String::new(),
                        value_type: ValueType::Unknown,
                        template: None,
                        is_reference_type: false,
                    })
                })
                .collect()
        };

        let call_template: Option<Box<GenericTemplate>> = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return,
            };
            arena
                .get(ast)
                .and_then(|n| n.as_function_call())
                .and_then(|call| call.generic_template.clone())
        };

        // ── 1. Try exact match ────────────────────────────────────────
        let parent = self.get_parent_with_children(ast);
        let found = parent.and_then(|p| self.get_child(p, &tag, true));

        if let Some(found) = found {
            if self.try_match_call(ast, found, &fn_id, call_template.as_deref(), &arg_types) {
                return;
            }
        }

        // ── 2. Search in namespace ────────────────────────────────────
        if let Some(ctx) = self.current_context() {
            let ns_ast = match ctx.ast {
                Some(a) => a,
                None => return,
            };
            if let Some(ns_id) = self.get_namespace(ns_ast) {
                if let Some(matched) = self.match_function_in_namespace(ns_id, &fn_id) {
                    if self.resolve_matched_call(ast, matched, call_template.as_deref(), &arg_types)
                    {
                        return;
                    }
                }
            }
        }

        // ── 3. If not found, try generic-aware match ──────────────────
        // Search scope again with generic inference
        if let Some(found) = found {
            if self.try_generic_match(ast, found, &fn_id, call_template.as_deref(), &arg_types) {
                return;
            }
        }

        // Search namespace with generic inference
        if let Some(ctx) = self.current_context() {
            let ns_ast = match ctx.ast {
                Some(a) => a,
                None => return,
            };
            if let Some(ns_id) = self.get_namespace(ns_ast) {
                if let Some(matched) = self.match_function_in_namespace(ns_id, &fn_id) {
                    if self.try_generic_match(
                        ast,
                        matched,
                        &fn_id,
                        call_template.as_deref(),
                        &arg_types,
                    ) {
                        return;
                    }
                }

                // Fallback: try matching by tag alone, then infer generics
                for child_id in self.get_ns_children(ns_id).unwrap_or_default() {
                    let child_kind = self.get_kind(child_id);
                    let child_id_str = self.get_id(child_id);
                    if child_kind == Some(AstKind::FunctionDeclaration)
                        && child_id_str.as_deref() == Some(&tag)
                    {
                        if self.try_generic_match(
                            ast,
                            child_id,
                            &fn_id,
                            call_template.as_deref(),
                            &arg_types,
                        ) {
                            return;
                        }
                    }
                }
            }
        }

        self.emit_error(
            "RES-FCALL-001",
            format!("Unresolved function call '{} {}'", tag, sig),
            ast,
        );
    }

    /// Try matching a call against a candidate function.
    fn try_match_call(
        &mut self,
        ast: NodeId,
        candidate: NodeId,
        fn_id: &FunctionId,
        call_template: Option<&GenericTemplate>,
        arg_types: &[DataType],
    ) -> bool {
        // First try pure match (signature equality or generics).
        if let Some(matched) = self.match_pure_function(candidate, fn_id) {
            return self.resolve_matched_call(ast, matched, call_template, arg_types);
        }

        if let Some(matched) = self.match_variadic_function(candidate, fn_id) {
            self.match_variadic_set_dt(ast, matched);
            if let Ok(mut arena) = self.arena.write() {
                if let Some(node) = arena.get_mut(ast) {
                    if let Some(call) = node.as_function_call_mut() {
                        call.tagged = Some(matched);
                    }
                }
            }
            self.set_resolved(ast);
            return true;
        }

        false
    }

    /// Apply generic inference and try matching a candidate function.
    /// Results are cached so repeated calls with the same (candidate, signature)
    /// skip inference and matching entirely.
    fn try_generic_match(
        &mut self,
        ast: NodeId,
        candidate: NodeId,
        fn_id: &FunctionId,
        call_template: Option<&GenericTemplate>,
        arg_types: &[DataType],
    ) -> bool {
        let has_generics = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return false,
            };
            arena
                .get(candidate)
                .and_then(|n| n.as_function())
                .and_then(|f| f.generic_template.as_ref())
                .is_some()
        };

        if !has_generics {
            return false;
        }

        // ── Cache lookup keyed by (function decl, concrete call signature) ──
        let cache_key = (candidate, fn_id.signature.clone());
        if let Some(&(matched, ref rt)) = self.generic_substitution_cache.get(&cache_key) {
            if let Ok(mut arena) = self.arena.write() {
                if let Some(node) = arena.get_mut(ast) {
                    if let Some(call) = node.as_function_call_mut() {
                        call.tagged = Some(matched);
                        call.data_type = rt.clone();
                    }
                }
            }
            self.set_resolved(ast);
            return true;
        }

        // Try to infer generic parameters.
        let inference = match self.infer_generic_for_call(candidate, call_template, arg_types) {
            Ok(ctx) => ctx,
            Err(_) => return false,
        };

        if inference.mapping.is_empty() {
            return false;
        }

        // Build the substituted signature.
        let mut new_sig = String::from("fn(");
        let decl_params = self.get_fn_params(candidate).unwrap_or_default();

        for (i, &param_id) in decl_params.iter().enumerate() {
            let is_mut = self
                .get_flags(param_id)
                .map(|f| f & FLAG_MUTABLE != 0)
                .unwrap_or(false);
            if is_mut {
                new_sig.push_str("mut ");
            }
            let dt = self.get_data_type(param_id);
            if let Some(ref data_type) = dt {
                let substituted = self.substitute_inferred(data_type, &inference);
                new_sig.push_str(&substituted.typename);
            } else {
                new_sig.push_str("unknown");
            }
            if i != decl_params.len() - 1 {
                new_sig.push_str(", ");
            }
        }
        new_sig.push(')');

        // Try matching with the substituted signature.
        let substituted_id = FunctionId {
            tag: fn_id.tag.clone(),
            signature: new_sig,
            ..Default::default()
        };

        if let Some(matched) = self.match_pure_function(candidate, &substituted_id) {
            let inferred_rt = self.infer_return_type(matched, &inference);
            let rt = inferred_rt.or_else(|| self.get_fn_return_type(matched).unwrap_or(None));

            // Populate cache before setting result.
            self.generic_substitution_cache
                .insert(cache_key, (matched, rt.clone()));

            if let Ok(mut arena) = self.arena.write() {
                if let Some(node) = arena.get_mut(ast) {
                    if let Some(call) = node.as_function_call_mut() {
                        call.tagged = Some(matched);
                        call.data_type = rt;
                    }
                }
            }
            self.set_resolved(ast);
            return true;
        }

        false
    }

    /// Common handler for when a call is matched to its declaration.
    fn resolve_matched_call(
        &mut self,
        ast: NodeId,
        matched: NodeId,
        call_template: Option<&GenericTemplate>,
        arg_types: &[DataType],
    ) -> bool {
        let scope = self.get_scope(matched).unwrap_or(0);
        let kind = self.get_kind(matched);

        if kind == Some(AstKind::VariableDeclaration)
            || kind == Some(AstKind::Identifier)
            || scope & SCOPE_LOCAL != 0
        {
            self.match_variadic_set_dt(ast, matched);
        } else {
            // Check if we should substitute generics into the return type.
            let rt = if let Some(ct) = call_template {
                self.substitute_return_type(matched, ct)
                    .or_else(|| self.get_fn_return_type(matched).unwrap_or(None))
            } else if !arg_types.is_empty() {
                // Try inference from arguments for return type.
                let has_generics = {
                    let arena = match self.arena.read().ok() {
                        Some(a) => a,
                        None => return true,
                    };
                    arena
                        .get(matched)
                        .and_then(|n| n.as_function())
                        .and_then(|f| f.generic_template.as_ref())
                        .is_some()
                };
                if has_generics {
                    if let Ok(inference) = self.infer_generic_for_call(matched, None, arg_types) {
                        if !inference.mapping.is_empty() {
                            self.infer_return_type(matched, &inference)
                        } else {
                            self.get_fn_return_type(matched).unwrap_or(None)
                        }
                    } else {
                        self.get_fn_return_type(matched).unwrap_or(None)
                    }
                } else {
                    self.get_fn_return_type(matched).unwrap_or(None)
                }
            } else {
                self.get_fn_return_type(matched).unwrap_or(None)
            };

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
        true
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

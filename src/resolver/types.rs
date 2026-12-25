use super::{LmkAstResolver, LmkTypeMetadata};
use crate::ast::{AstKind, AstValue, DataType, NodeId, ValueType};
use std::collections::hash_map::DefaultHasher;
use std::hash::{Hash, Hasher};

impl LmkAstResolver {
    pub fn get_runtime_alias(&self, alias: &str, prefix: &str) -> String {
        let mut hasher = DefaultHasher::new();
        alias.hash(&mut hasher);
        let hash = hasher.finish();
        format!("{}_{:x}", prefix, hash)
    }

    pub fn get_type_metadata_by_alias(&self, alias: &str) -> Option<&LmkTypeMetadata> {
        self.type_alias_map.get(alias)
    }

    pub fn add_type_metadata(&mut self, alias: &str, id: u64, data_type: DataType) {
        let prefix = match self.arena.read().ok() {
            Some(arena) => match data_type.type_data {
                Some(td) => match arena.get(td) {
                    Some(node) if node.is_class_like() => "class$type",
                    Some(node) => match node.kind {
                        AstKind::TupleType => "tuple$type",
                        AstKind::FunctionalType => "fn$type",
                        AstKind::GenericType => "template$type",
                        AstKind::TypeAlias => "alias$type",
                        _ => "type",
                    },
                    None => "type",
                },
                None => "type",
            },
            None => "type",
        };

        let runtime_alias = self.get_runtime_alias(alias, prefix);
        let metadata = LmkTypeMetadata {
            alias: alias.to_owned(),
            type_id: id,
            runtime_alias,
            type_node: Some(data_type),
        };
        self.type_metadata_map.insert(id, metadata.clone());
        self.type_alias_map.insert(alias.to_owned(), metadata);
    }

    pub fn resolve_type_identifier(&mut self, type_identifier: NodeId) {
        let (kind, id) = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return,
            };
            let node = match arena.get(type_identifier) {
                Some(n) => n,
                None => return,
            };
            (node.kind, node.id.clone())
        };

        if kind != AstKind::TypeIdentifier {
            self.emit_error(
                "RES-TYPEID-001",
                format!("Invalid type identifier: {}", id),
                type_identifier,
            );
            return;
        }

        if let Some(dt) = self.get_data_type(type_identifier) {
            self.resolve_type(&dt);
        }
    }

    pub fn resolve_type_alias(&mut self, type_alias: NodeId) {
        let alias = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return,
            };
            let node = match arena.get(type_alias) {
                Some(n) => n,
                None => return,
            };
            let ta = match node.as_type_alias() {
                Some(t) => t,
                None => return,
            };
            (ta.alias.clone(), ta.mapping.clone())
        };

        if alias.0.is_empty() {
            self.emit_error(
                "RES-TYPEALIAS-001",
                "Type alias is missing".to_owned(),
                type_alias,
            );
            return;
        }
        if alias.1.is_empty() {
            self.emit_error(
                "RES-TYPEALIAS-002",
                format!("Type alias '{}' has no mapping", alias.0),
                type_alias,
            );
            return;
        }

        let alias_dt = DataType {
            type_data: None,
            typename: alias.0,
            value_type: ValueType::Object,
            template: None,
            is_reference_type: false,
        };
        self.resolve_type(&alias_dt);

        let mapping_dt = DataType {
            type_data: None,
            typename: alias.1,
            value_type: ValueType::Object,
            template: None,
            is_reference_type: false,
        };
        self.resolve_type(&mapping_dt);
    }

    pub fn resolve_functional_type(&mut self, data_type: &DataType) {
        let type_id = match data_type.type_data {
            Some(id) => id,
            None => return,
        };

        let ft_params = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return,
            };
            let node = match arena.get(type_id) {
                Some(n) => n,
                None => return,
            };
            let ft = match node.as_functional_type() {
                Some(t) => t,
                None => return,
            };
            (ft.params.clone(), ft.return_type.clone())
        };

        for &param_id in &ft_params.0 {
            self.resolve_type_identifier(param_id);
        }

        if let Some(ref return_type) = ft_params.1 {
            self.resolve_type(return_type);
        }
    }

    pub fn resolve_concrete_type(&mut self, data_type: &DataType) {
        let (enclosing_class, _) = self.try_resolve_with_generic_template(data_type);

        if data_type.type_data.is_some() {
            return;
        }

        if data_type.typename.is_empty() && data_type.type_data.is_none() {
            return;
        }

        // Handle 'Self' type
        if data_type.typename == "Self" {
            if let Some(class) = enclosing_class {
                let class_alias = self.get_alias(class).unwrap_or_default();
                let dt = DataType {
                    type_data: Some(class),
                    typename: class_alias,
                    value_type: ValueType::Object,
                    template: None,
                    is_reference_type: false,
                };
                let _ = dt; // We can't modify data_type since it's &, but we store metadata
                return;
            } else {
                self.emit_error(
                    "RES-TYPE-003",
                    "Unexpected 'Self' type reference outside of an enclosing class".to_owned(),
                    data_type.type_data.unwrap_or(usize::MAX),
                );
            }
            return;
        }

        // Look up in current namespace
        if let Some(ctx) = self.current_context() {
            let ns_ast = match ctx.ast {
                Some(a) => a,
                None => return,
            };
            if let Some(ns_id) = self.get_namespace(ns_ast) {
                let found = {
                    let arena = match self.arena.read().ok() {
                        Some(a) => a,
                        None => return,
                    };
                    let found = self.lookup_symbol_in_namespace(&arena, ns_id, &data_type.typename);
                    if let Some(found) = found {
                        if let Some(node) = arena.get(found) {
                            if node.resolved_kind == AstKind::BaseImplementation {
                                drop(arena);
                                self.resolve_base_implementation(found);
                            }
                        }
                    }
                    found
                };
                if found.is_some() {
                    return;
                }
            }
        }

        // ── Template instantiation: Box[string] where namespace has Box[type T] ──
        if let Some(ref call_template) = data_type.template {
            let base_name = match data_type.typename.split('[').next() {
                Some(n) if !n.is_empty() && n != data_type.typename => n,
                _ => return,
            };

            let ns_ast = self.current_context().and_then(|ctx| ctx.ast);
            let ns_id = ns_ast.and_then(|a| self.get_namespace(a));

            if let Some(ns_id) = ns_id {
                // Collect declaration template while holding the read lock,
                // then drop it before calling any function that acquires the
                // same lock again (e.g. is_template_satisfied_by).
                let base_and_decl = {
                    let arena = match self.arena.read().ok() {
                        Some(a) => a,
                        None => return,
                    };
                    self.lookup_symbol_in_namespace(&arena, ns_id, base_name)
                        .and_then(|bn| {
                            let gt = match &arena.get(bn) {
                                Some(n) => match &n.value {
                                    AstValue::Class(c) => c.generic_template.clone(),
                                    AstValue::Enum(e) => e.generic_template.clone(),
                                    AstValue::Base(b) => b.generic_template.clone(),
                                    _ => None,
                                },
                                None => None,
                            };
                            gt.map(|g| (bn, g))
                        })
                };

                if let Some((base_node, decl_template)) = base_and_decl {
                    match self.is_template_satisfied_by(&decl_template, call_template) {
                        Ok(()) => {
                            let resolved = DataType {
                                type_data: Some(base_node),
                                typename: data_type.typename.clone(),
                                value_type: ValueType::Object,
                                template: None,
                                is_reference_type: false,
                            };
                            let type_id = self.next_type_id();
                            self.add_type_metadata(&data_type.typename, type_id, resolved);
                        }
                        Err(e) => {
                            self.emit_error(
                                "RES-TYPE-005",
                                format!(
                                    "Template arguments for '{}' do not satisfy constraints: {}",
                                    base_name, e
                                ),
                                data_type.type_data.unwrap_or(usize::MAX),
                            );
                        }
                    }
                }
            }
        }
    }

    fn try_resolve_with_generic_template(
        &mut self,
        data_type: &DataType,
    ) -> (Option<NodeId>, Option<NodeId>) {
        let current_ctx = match self.current_context() {
            Some(ctx) => ctx,
            None => return (None, None),
        };

        let current_ast = match current_ctx.ast {
            Some(id) => id,
            None => return (None, None),
        };

        let cache_key = (current_ast, data_type.typename.clone());
        if let Some(&cached) = self.generic_type_param_cache.get(&cache_key) {
            return cached;
        }

        // Find enclosing function for template matching
        let enclosing_function = self.get_parent_of_kind(current_ast, AstKind::FunctionDeclaration);
        let enclosing_class = self.get_parent_of_kind(current_ast, AstKind::ClassDeclaration);

        let result = 'search: {
            // Try with function generic template
            if let Some(func_id) = enclosing_function {
                let gt = {
                    let arena = match self.arena.read().ok() {
                        Some(a) => a,
                        None => break 'search (enclosing_class, enclosing_function),
                    };
                    let node = match arena.get(func_id) {
                        Some(n) => n,
                        None => break 'search (enclosing_class, enclosing_function),
                    };
                    node.as_function()
                        .and_then(|f| f.generic_template.clone().map(|b| *b))
                };
                if let Some(ref gt) = gt {
                    for arg in &gt.list {
                        if arg.typename == data_type.typename {
                            break 'search (enclosing_class, enclosing_function);
                        }
                    }
                }
            }

            // Try with class generic template
            if let Some(class_id) = enclosing_class {
                let gt = {
                    let arena = match self.arena.read().ok() {
                        Some(a) => a,
                        None => break 'search (enclosing_class, enclosing_function),
                    };
                    let node = match arena.get(class_id) {
                        Some(n) => n,
                        None => break 'search (enclosing_class, enclosing_function),
                    };
                    match &node.value {
                        AstValue::Class(c) => c.generic_template.clone().map(|b| *b),
                        AstValue::Enum(e) => e.generic_template.clone().map(|b| *b),
                        AstValue::Base(b) => b.generic_template.clone().map(|b| *b),
                        _ => None,
                    }
                };
                if let Some(ref gt) = gt {
                    for arg in &gt.list {
                        if arg.typename == data_type.typename {
                            break 'search (enclosing_class, enclosing_function);
                        }
                    }
                }
            }

            (enclosing_class, enclosing_function)
        };

        self.generic_type_param_cache.insert(cache_key, result);
        result
    }

    fn get_parent_of_kind(&self, ast: NodeId, kind: AstKind) -> Option<NodeId> {
        let arena = match self.arena.read().ok() {
            Some(a) => a,
            None => return None,
        };
        let mut current = ast;
        let mut depth = 0u32;
        loop {
            depth += 1;
            if depth > 512 {
                return None;
            }
            let node = match arena.get(current) {
                Some(n) => n,
                None => return None,
            };
            if node.kind == kind || node.resolved_kind == kind {
                return Some(current);
            }
            current = match node.parent {
                Some(p) => p,
                None => return None,
            };
        }
    }

    pub fn resolve_from_generic_template(&mut self, data_type: &DataType) {
        let (enclosing_class, enclosing_function) =
            self.try_resolve_with_generic_template(data_type);

        if enclosing_class.is_none() && enclosing_function.is_none() {
            self.emit_error(
                "RES-TYPE-004",
                format!(
                    "No enclosing class or function found for type '{}'. Cannot resolve from generic template.",
                    data_type.typename
                ),
                data_type.type_data.unwrap_or(usize::MAX),
            );
        }
    }

    pub fn resolve_tuple_type(&mut self, data_type: &DataType) {
        let type_id = match data_type.type_data {
            Some(id) => id,
            None => return,
        };

        let children = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return,
            };
            let node = match arena.get(type_id) {
                Some(n) => n,
                None => return,
            };
            node.as_block()
                .map(|b| b.children.clone())
                .unwrap_or_default()
        };

        for &param_id in &children {
            let dt = {
                let arena = match self.arena.read().ok() {
                    Some(a) => a,
                    None => break,
                };
                let n = match arena.get(param_id) {
                    Some(n) => n,
                    None => break,
                };
                if n.kind == AstKind::TypeIdentifier {
                    Some(DataType {
                        type_data: Some(param_id),
                        typename: n.alias.clone(),
                        value_type: ValueType::Object,
                        template: None,
                        is_reference_type: false,
                    })
                } else {
                    None
                }
            };
            if let Some(dt) = dt {
                self.resolve_type(&dt);
            }
        }
    }

    pub fn resolve_generic_type(&mut self, data_type: &DataType) {
        let type_id = match data_type.type_data {
            Some(id) => id,
            None => return,
        };

        let filters = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return,
            };
            let node = match arena.get(type_id) {
                Some(n) => n,
                None => return,
            };
            match node.as_generic_type() {
                Some(gt) => gt.filters.clone(),
                None => return,
            }
        };

        for &filter_id in &filters {
            let constraint_dt = {
                let arena = match self.arena.read().ok() {
                    Some(a) => a,
                    None => return,
                };
                let filter_node = match arena.get(filter_id) {
                    Some(n) => n,
                    None => continue,
                };
                DataType {
                    type_data: Some(filter_id),
                    typename: filter_node.alias.clone(),
                    value_type: ValueType::Object,
                    template: None,
                    is_reference_type: false,
                }
            };
            self.resolve_type(&constraint_dt);
        }
    }

    pub fn resolve_type(&mut self, data_type: &DataType) {
        match data_type.value_type {
            ValueType::Functional => {
                self.resolve_functional_type(data_type);
            }
            ValueType::Tuple => {
                self.resolve_tuple_type(data_type);
            }
            ValueType::Object => {
                if data_type.type_data.is_some() {
                    return;
                }

                // Check cache
                if let Some(meta) = self.get_type_metadata_by_alias(&data_type.typename) {
                    if meta.type_node.as_ref().and_then(|t| t.type_data).is_some() {
                        return;
                    }
                }

                // Resolve template argument types before the enclosing type.
                if let Some(ref template) = data_type.template {
                    for arg_dt in &template.list {
                        self.resolve_type(arg_dt);
                    }
                }

                self.resolve_concrete_type(data_type);
            }
            ValueType::Generic => {
                if data_type.type_data.is_some() {
                    return;
                }

                if let Some(meta) = self.get_type_metadata_by_alias(&data_type.typename) {
                    if meta.type_node.as_ref().and_then(|t| t.type_data).is_some() {
                        return;
                    }
                }

                self.resolve_from_generic_template(data_type);
            }
            _ => {}
        }

        // Register type metadata if resolved.
        // Guard: if resolve_concrete_type already cached the result (e.g. for a
        // template-instantiated type like Box[string]), don't overwrite with this
        // incomplete DataType whose type_data may still be None.
        if data_type.type_data.is_some() && !data_type.typename.is_empty() {
            let type_id = self.next_type_id();
            self.add_type_metadata(&data_type.typename, type_id, data_type.clone());
        } else if !data_type.typename.is_empty()
            && self
                .get_type_metadata_by_alias(&data_type.typename)
                .and_then(|m| m.type_node.as_ref())
                .and_then(|t| t.type_data)
                .is_some()
        {
            // Already cached — nothing to do.
        }
    }
}

use super::LmkAstResolver;
use crate::ast::{AstKind, AstOp, AstValue, DataType, LmkIdentifier, NodeId, ValueType};

impl LmkAstResolver {
    pub fn resolve_expression(&mut self, ast: NodeId) {
        if self.is_resolved(ast) {
            return;
        }

        let is_expr = self.get_kind(ast) == Some(AstKind::Expression);

        if !is_expr {
            self.resolve_expression_unit(ast);
            return;
        }

        self.resolve_binary_expression(ast);
        self.set_resolved(ast);
    }

    pub fn resolve_expression_unit(&mut self, ast: NodeId) {
        let kind = self.get_kind(ast);

        match kind {
            Some(AstKind::FunctionDeclaration) => self.resolve_value_function(ast),
            Some(AstKind::ObjectReference) => self.resolve_object_reference(ast),
            Some(AstKind::StaticReference) => self.resolve_static_reference(ast),
            Some(AstKind::VariableDeclaration) => self.resolve_variable_declaration(ast),
            Some(AstKind::Expression) => self.resolve_expression(ast),
            Some(AstKind::TupleLiteral) => self.resolve_tuple_literal(ast),
            Some(AstKind::ListLiteral) => self.resolve_array_literal(ast),
            Some(AstKind::ObjectLiteral) => self.resolve_object_literal(ast),
            Some(AstKind::ContextLiteral) => {}
            Some(AstKind::FunctionCall) => self.resolve_function_call(ast),
            Some(AstKind::Identifier) => self.resolve_identifier(ast),
            Some(AstKind::StringLiteral) => self.resolve_string_literal(ast),
            Some(AstKind::FunctionArgument) => {
                let tagged = {
                    let arena = self.arena.read().ok();
                    arena.and_then(|a| {
                        a.get(ast)
                            .and_then(|n| n.as_identifier())
                            .and_then(|id| id.tagged)
                    })
                };
                if let Some(tagged) = tagged {
                    self.resolve_expression(tagged);
                    let dt = self.get_data_type(tagged);
                    if let Some(dt) = dt {
                        if let Ok(mut arena) = self.arena.write() {
                            if let Some(node) = arena.get_mut(ast) {
                                if let Some(id) = node.as_identifier_mut() {
                                    id.data_type = Some(dt);
                                }
                            }
                        }
                    }
                }
            }
            _ => {}
        }
    }

    pub fn resolve_value_function(&mut self, ast: NodeId) {
        if self.is_resolved(ast) {
            return;
        }

        let ns_id = {
            let arena = self.arena.read().ok();
            arena.and_then(|a| {
                let node = a.get(ast)?;
                node.context
                    .or(node.parent)
                    .and_then(|ctx| self.get_namespace(ctx))
            })
        };

        let Some(ns_id) = ns_id else { return };

        let unique_id = format!("fn$_{}", ast);
        {
            if let Ok(mut arena) = self.arena.write() {
                if let Some(node) = arena.get_mut(ast) {
                    node.id.clone_from(&unique_id);
                    node.alias.clone_from(&unique_id);
                }
            }
        }

        self.resolve_function_declaration(ast);

        let dt = self.get_data_type(ast);
        {
            if let Ok(mut arena) = self.arena.write() {
                if let Some(node) = arena.get_mut(ast) {
                    node.kind = AstKind::Identifier;
                    node.value = AstValue::Identifier(Box::new(LmkIdentifier {
                        tagged: Some(ast),
                        data_type: dt,
                    }));
                    node.id = unique_id;
                    node.resolved = true;
                }
            }
        }

        // Add this anonymous function to its parent namespace's children
        if let Ok(mut arena) = self.arena.write() {
            if let Some(ns_node) = arena.get_mut(ns_id) {
                if let Some(ns) = ns_node.as_namespace_mut() {
                    ns.children.children.push(ast);
                }
            }
        }
    }

    pub fn resolve_binary_expression(&mut self, ast: NodeId) {
        if self.is_resolved(ast) {
            return;
        }

        let (left, right, op) = match self.get_expression_data(ast) {
            Some(data) => data,
            None => return,
        };

        let Some(op) = op else { return };

        match op {
            AstOp::UnaryNegate | AstOp::Not => {
                self.resolve_unary_expression(ast);
                return;
            }
            AstOp::Typecast => {
                self.resolve_typecast(ast);
                return;
            }
            AstOp::InstanceOf => {
                self.resolve_instance_of(ast);
                return;
            }
            AstOp::SubscriptGet => {
                self.resolve_subscript_get(ast);
                return;
            }
            AstOp::SubscriptSet => {
                self.resolve_subscript_set(ast);
                return;
            }
            AstOp::Async => {
                self.resolve_async(ast);
                return;
            }
            AstOp::AsyncVoid => {
                self.resolve_async_void(ast);
                return;
            }
            _ => {}
        }

        if matches!(
            op,
            AstOp::InlineAssign
                | AstOp::AssignConstruct
                | AstOp::AssignAdd
                | AstOp::AssignSubtract
                | AstOp::AssignMultiply
                | AstOp::AssignRemainder
                | AstOp::AssignDivide
        ) {
            if let Some(l) = left {
                self.resolve_expression_unit(l);
            }
            if let Some(r) = right {
                self.resolve_expression(r);
            }
            self.resolve_assignment_expression(ast);
            return;
        }

        if let Some(l) = left {
            self.resolve_expression(l);
        }
        if let Some(r) = right {
            self.resolve_expression(r);
        }

        if self.is_logical_operation(op) {
            self.validate_logical_expression(ast);
            if let Some(ns_id) = self.get_namespace(ast) {
                let bt = self.lookup_type_in_ns(ns_id, "boolean");
                if let Some(bt) = bt {
                    self.set_expr_data_type(ast, bt);
                }
            }
        } else {
            self.validate_math_expression(ast);
            if let Some(ns_id) = self.get_namespace(ast) {
                let it = self.lookup_type_in_ns(ns_id, "int32");
                if let Some(it) = it {
                    self.set_expr_data_type(ast, it);
                }
            }
        }

        self.set_resolved(ast);
    }

    pub fn resolve_unary_expression(&mut self, ast: NodeId) {
        let left = {
            let arena = self.arena.read().ok();
            arena.and_then(|a| {
                a.get(ast)
                    .and_then(|n| n.as_expression())
                    .and_then(|e| e.left)
            })
        };
        let op = {
            let arena = self.arena.read().ok();
            arena.and_then(|a| {
                a.get(ast)
                    .and_then(|n| n.as_expression())
                    .and_then(|e| e.operator)
            })
        };

        if let Some(l) = left {
            self.resolve_expression(l);
        }

        if op == Some(AstOp::Not) {
            if let Some(ns_id) = self.get_namespace(ast) {
                let bt = self.lookup_type_in_ns(ns_id, "boolean");
                if let Some(bt) = bt {
                    self.set_expr_data_type(ast, bt);
                }
            }
        } else if let Some(l) = left {
            let dt = self.get_data_type(l);
            self.set_expr_data_type(ast, dt.unwrap_or_default());
        }
    }

    pub fn resolve_typecast(&mut self, ast: NodeId) {
        let left = {
            let arena = self.arena.read().ok();
            arena.and_then(|a| {
                a.get(ast)
                    .and_then(|n| n.as_expression())
                    .and_then(|e| e.left)
            })
        };
        if let Some(l) = left {
            self.resolve_expression(l);
        }

        let rhs_dt = {
            let arena = self.arena.read().ok();
            arena.and_then(|a| {
                a.get(ast)
                    .and_then(|n| n.as_expression())
                    .and_then(|e| e.right)
                    .and_then(|right| self.get_data_type(right))
            })
        };

        if let Some(dt) = rhs_dt {
            self.set_expr_data_type(ast, dt);
        }
    }

    pub fn resolve_assignment_expression(&mut self, ast: NodeId) {
        let (lhs_dt, rhs_dt) = {
            let arena = self.arena.read().ok();
            let a = match arena {
                Some(a) => a,
                _ => return,
            };
            let node = match a.get(ast) {
                Some(n) => n,
                _ => return,
            };
            let e = match node.as_expression() {
                Some(e) => e,
                _ => return,
            };
            let lhs = e.left.and_then(|l| self.get_data_type(l));
            let rhs = e.right.and_then(|r| self.get_data_type(r));
            (lhs, rhs)
        };

        if let (Some(ref lhs), Some(ref rhs)) = (lhs_dt.as_ref(), rhs_dt.as_ref()) {
            if lhs.typename != rhs.typename {
                self.emit_error(
                    "RES-ASSIGN-001",
                    format!(
                        "Invalid assignment. Expected a value of type '{}' but found '{}'.",
                        lhs.typename, rhs.typename
                    ),
                    ast,
                );
            }
        }

        if let Some(dt) = lhs_dt {
            self.set_expr_data_type(ast, dt);
        }
    }

    pub fn resolve_subscript_get(&mut self, ast: NodeId) {
        let (left, right, _) = match self.get_expression_data(ast) {
            Some(d) => d,
            None => return,
        };
        if let Some(l) = left {
            self.resolve_expression(l);
        }
        if let Some(r) = right {
            self.resolve_expression(r);
        }
    }

    pub fn resolve_subscript_set(&mut self, ast: NodeId) {
        let (left, right, _) = match self.get_expression_data(ast) {
            Some(d) => d,
            None => return,
        };
        if let Some(l) = left {
            self.resolve_expression(l);
        }
        if let Some(r) = right {
            self.resolve_expression(r);
        }
    }

    pub fn resolve_instance_of(&mut self, ast: NodeId) {
        let left = {
            let arena = self.arena.read().ok();
            arena.and_then(|a| {
                a.get(ast)
                    .and_then(|n| n.as_expression())
                    .and_then(|e| e.left)
            })
        };
        if let Some(l) = left {
            self.resolve_expression(l);
        }

        if let Some(ns_id) = self.get_namespace(ast) {
            let bt = self.lookup_type_in_ns(ns_id, "boolean");
            if let Some(bt) = bt {
                self.set_expr_data_type(ast, bt);
            }
        }
    }

    pub fn validate_logical_expression(&mut self, _ast: NodeId) {}

    pub fn validate_math_expression(&mut self, _ast: NodeId) {}

    pub fn resolve_identifier(&mut self, ast: NodeId) {
        let id = self.get_id(ast);
        let Some(id) = id else { return };

        let parent = self.get_parent_with_children(ast);

        if let Some(parent) = parent {
            if let Some(found) = self.get_child(parent, &id, true) {
                self.resolve_expression(found);
                let dt = self.get_data_type(found);
                if let Ok(mut arena) = self.arena.write() {
                    if let Some(node) = arena.get_mut(ast) {
                        if let Some(ident) = node.as_identifier_mut() {
                            ident.tagged = Some(found);
                            ident.data_type = dt;
                        }
                    }
                }
                return;
            }
        }

        self.emit_error(
            "RES-IDENT-001",
            format!("Unresolved identifier '{}'", id),
            ast,
        );
    }

    pub fn resolve_object_reference(&mut self, ast: NodeId) {
        let (head, _, name) = match self.get_property_reference(ast) {
            Some(d) => d,
            None => {
                self.emit_error("RES-REF-001", "Invalid object reference".to_owned(), ast);
                return;
            }
        };

        let obj = head;
        let Some(obj) = obj else {
            self.emit_error("RES-REF-001", "Invalid object reference".to_owned(), ast);
            return;
        };

        self.resolve_expression(obj);
        let obj_type = self.get_data_type(obj);

        let obj_type = match obj_type {
            Some(t) => t,
            None => {
                self.emit_error("RES-REF-002", "Unresolved object type".to_owned(), ast);
                return;
            }
        };

        if let Some(type_data) = obj_type.type_data {
            if let Some(found) = self.get_child(type_data, &name, false) {
                let dt = self.get_data_type(found);
                self.set_data_type(ast, dt.unwrap_or_default());
            } else {
                self.emit_error(
                    "RES-REF-003",
                    format!(
                        "Unresolved property '{}' in object of type '{}'",
                        name, obj_type.typename
                    ),
                    ast,
                );
            }
        }
    }

    pub fn resolve_static_reference(&mut self, ast: NodeId) {
        let (_, val, name) = match self.get_property_reference(ast) {
            Some(d) => d,
            None => return,
        };

        let obj = {
            let arena = self.arena.read().ok();
            arena.and_then(|a| {
                a.get(ast)
                    .and_then(|n| n.as_property_reference())
                    .and_then(|r| r.head)
            })
        };

        if let Some(obj) = obj {
            self.resolve_expression(obj);
            let obj_type = self.get_data_type(obj);
            if let Some(ref obj_type) = obj_type {
                if let Some(type_data) = obj_type.type_data {
                    if let Some(found) = self.get_child(type_data, &name, false) {
                        let dt = self.get_data_type(found);
                        self.set_data_type(ast, dt.unwrap_or_default());
                        return;
                    }
                }
            }
        }

        if let Some(val) = val {
            self.resolve_expression(val);
        }
    }

    pub fn resolve_tuple_literal(&mut self, ast: NodeId) {
        let children = self.get_block_children(ast);
        if let Some(children) = children {
            for child in children {
                self.resolve_expression(child);
            }
        }
    }

    pub fn resolve_array_literal(&mut self, ast: NodeId) {
        let children = self.get_block_children(ast);
        if let Some(children) = children {
            for child in children {
                self.resolve_expression(child);
            }
        }
    }

    pub fn resolve_object_literal(&mut self, ast: NodeId) {
        let properties = {
            let arena = self.arena.read().ok();
            arena.and_then(|a| {
                a.get(ast)
                    .and_then(|n| n.as_object_literal())
                    .map(|ol| ol.properties.clone())
            })
        };

        if let Some(properties) = properties {
            for prop in properties {
                if let Some(val) = prop.value {
                    self.resolve_expression(val);
                }
            }
        }
    }

    pub fn resolve_async(&mut self, ast: NodeId) {
        let left = {
            let arena = self.arena.read().ok();
            arena.and_then(|a| {
                a.get(ast)
                    .and_then(|n| n.as_expression())
                    .and_then(|e| e.left)
            })
        };
        if let Some(l) = left {
            self.resolve_expression(l);
        }

        if let Some(ns_id) = self.get_namespace(ast) {
            let tt = self.lookup_type_in_ns(ns_id, "Task");
            if let Some(tt) = tt {
                self.set_expr_data_type(ast, tt);
            }
        }
    }

    pub fn resolve_async_void(&mut self, ast: NodeId) {
        let left = {
            let arena = self.arena.read().ok();
            arena.and_then(|a| {
                a.get(ast)
                    .and_then(|n| n.as_expression())
                    .and_then(|e| e.left)
            })
        };
        if let Some(l) = left {
            self.resolve_expression(l);
        }

        if let Some(ns_id) = self.get_namespace(ast) {
            let tt = self.lookup_type_in_ns(ns_id, "Task");
            if let Some(tt) = tt {
                self.set_expr_data_type(ast, tt);
            }
        }
    }

    // ── Internal helpers for this file ─────────────────────────────

    fn lookup_type_in_ns(&self, ns_id: NodeId, name: &str) -> Option<DataType> {
        let arena = self.arena.read().ok()?;
        let found = self.lookup_symbol_in_namespace(&arena, ns_id, name)?;
        let node = arena.get(found)?;
        Some(DataType {
            type_data: Some(found),
            typename: node.alias.clone(),
            value_type: ValueType::Object,
            template: None,
            is_reference_type: false,
        })
    }

    fn set_expr_data_type(&self, ast: NodeId, dt: DataType) {
        if let Ok(mut arena) = self.arena.write() {
            if let Some(node) = arena.get_mut(ast) {
                if let Some(e) = node.as_expression_mut() {
                    e.data_type = Some(dt);
                }
            }
        }
    }
}

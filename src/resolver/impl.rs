use super::LmkAstResolver;
use crate::ast::{AstKind, AstValue, DataType, FunctionId, NodeId};
use crate::parser::types::ResolvedContext;

impl LmkAstResolver {
    pub fn get_type_by_name(&self, name: &str) -> Option<NodeId> {
        let current_ctx = self.current_context()?;
        let arena = self.arena.read().ok()?;
        let ns_id = self.get_namespace(current_ctx.ast?)?;
        self.lookup_symbol_in_namespace(&arena, ns_id, name)
    }

    pub fn get_parent_with_children(&self, ast: NodeId) -> Option<NodeId> {
        let arena = self.arena.read().ok()?;
        let mut current = ast;
        let mut depth = 0u32;
        loop {
            depth += 1;
            if depth > 512 {
                return None;
            }
            let node = arena.get(current)?;
            match node.parent {
                None => return None,
                Some(parent) => {
                    let parent_node = arena.get(parent)?;
                    if Self::is_parent_type_value(&parent_node.value) {
                        return Some(parent);
                    }
                    current = parent;
                }
            }
        }
    }

    pub fn is_parent_type_value(value: &AstValue) -> bool {
        matches!(
            value,
            AstValue::Namespace(_)
                | AstValue::Function(_)
                | AstValue::Class(_)
                | AstValue::Base(_)
                | AstValue::Enum(_)
                | AstValue::Conditional(_)
                | AstValue::Block(_)
                | AstValue::BaseImplementation(_)
        )
    }

    pub fn get_child(&self, parent: NodeId, id: &str, recursive: bool) -> Option<NodeId> {
        let arena = self.arena.read().ok()?;
        Self::get_child_inner(&arena, parent, id, recursive)
    }

    fn get_child_inner(
        arena: &crate::ast::AstArena,
        parent: NodeId,
        id: &str,
        recursive: bool,
    ) -> Option<NodeId> {
        let parent_node = arena.get(parent)?;
        let children = match &parent_node.value {
            AstValue::Namespace(ns) => Some(&ns.children.children[..]),
            AstValue::Base(base) => Some(&base.children.children[..]),
            AstValue::Class(c) => Some(&c.children.children[..]),
            AstValue::Enum(e) => Some(&e.children.children[..]),
            AstValue::Function(f) => {
                for &param in &f.params {
                    if let Some(p) = arena.get(param) {
                        if p.id == id {
                            return Some(param);
                        }
                    }
                }
                Some(&f.children.children[..])
            }
            AstValue::Conditional(c) => Some(&c.children.children[..]),
            AstValue::BaseImplementation(impl_data) => Some(&impl_data.children.children[..]),
            _ => None,
        };

        if let Some(child_list) = children {
            for &child in child_list {
                if let Some(c) = arena.get(child) {
                    if c.id == id {
                        return Some(child);
                    }
                }
            }
        }

        if recursive {
            if let Some(p) = parent_node.parent {
                return Self::get_child_inner(arena, p, id, recursive);
            }
        }

        None
    }

    pub fn is_logical_operation(&self, op: crate::ast::AstOp) -> bool {
        matches!(
            op,
            crate::ast::AstOp::ConditionalAnd
                | crate::ast::AstOp::ConditionalOr
                | crate::ast::AstOp::Equals
                | crate::ast::AstOp::NotEquals
                | crate::ast::AstOp::Lesser
                | crate::ast::AstOp::Greater
                | crate::ast::AstOp::LesserOrEqual
                | crate::ast::AstOp::GreaterOrEqual
        )
    }

    pub fn is_valid_tuple_index(&self, item: &str) -> bool {
        if item.is_empty() {
            return false;
        }
        item.chars().all(|c| c.is_ascii_digit())
    }

    pub fn match_pure_function(&self, ast: NodeId, fn_id: &FunctionId) -> Option<NodeId> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        if node.kind != AstKind::FunctionDeclaration {
            return None;
        }
        let fn_data = node.as_function()?;

        if fn_data
            .identifier
            .as_ref()
            .map_or(true, |id| id.signature.is_empty())
        {
            return None;
        }

        let decl_sig = fn_data
            .identifier
            .as_ref()
            .map(|id| id.signature.clone())
            .unwrap_or_default();

        if decl_sig == fn_id.signature {
            return Some(ast);
        }

        None
    }

    pub fn match_variadic_function(&self, ast: NodeId, fn_id: &FunctionId) -> Option<NodeId> {
        let data_type = self.get_data_type(ast)?;
        let type_data = data_type.type_data?;
        let arena = self.arena.read().ok()?;
        let type_node = arena.get(type_data)?;
        if type_node.kind != AstKind::FunctionalType {
            return None;
        }
        let ft = type_node.as_functional_type()?;

        if fn_id.signature != data_type.typename && fn_id.signature != ft.signature {
            return None;
        }

        Some(ast)
    }

    pub fn match_function_in_namespace(&self, ns: NodeId, fn_id: &FunctionId) -> Option<NodeId> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ns)?;
        let ns_data = node.as_namespace()?;

        for &child in &ns_data.children.children {
            let c = arena.get(child)?;
            if c.kind == AstKind::FunctionDeclaration && c.id == fn_id.tag {
                if self.match_pure_function(child, fn_id).is_some() {
                    return Some(child);
                }
            } else if c.kind == AstKind::VariableDeclaration && c.id == fn_id.tag {
                if self.match_variadic_function(child, fn_id).is_some() {
                    return Some(child);
                }
            }
        }
        None
    }

    pub fn push_context_for_ast(&mut self, ast: NodeId) {
        let mut ctx = ResolvedContext::default();
        ctx.ast = Some(ast);
        self.push_context(ctx);
    }

    // ── Resolved flag management ──────────────────────────────────────

    pub fn set_resolved(&mut self, ast: NodeId) {
        if let Ok(mut arena) = self.arena.write() {
            if let Some(node) = arena.get_mut(ast) {
                node.resolved = true;
            }
        }
    }

    pub fn is_resolved(&self, ast: NodeId) -> bool {
        let arena = match self.arena.read().ok() {
            Some(a) => a,
            None => return false,
        };
        arena.get(ast).map(|n| n.resolved).unwrap_or(false)
    }

    pub fn mark_namespace_preprocessed(&mut self, ns_id: NodeId) {
        if let Ok(mut arena) = self.arena.write() {
            if let Some(node) = arena.get_mut(ns_id) {
                if let Some(ns) = node.as_namespace_mut() {
                    ns.preprocessed = true;
                }
            }
        }
    }

    pub fn is_namespace_preprocessed(&self, ns_id: NodeId) -> bool {
        let arena = match self.arena.read().ok() {
            Some(a) => a,
            None => return false,
        };
        arena
            .get(ns_id)
            .and_then(|n| n.as_namespace())
            .map(|ns| ns.preprocessed)
            .unwrap_or(false)
    }

    // ── Read-only query helpers ───────────────────────────────────────

    pub fn get_kind(&self, ast: NodeId) -> Option<AstKind> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        Some(node.kind)
    }

    pub fn get_id(&self, ast: NodeId) -> Option<String> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        Some(node.id.clone())
    }

    pub fn get_alias(&self, ast: NodeId) -> Option<String> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        Some(node.alias.clone())
    }

    pub fn get_flags(&self, ast: NodeId) -> Option<u32> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        Some(node.flags)
    }

    pub fn get_scope(&self, ast: NodeId) -> Option<u32> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        Some(node.scope)
    }

    pub fn get_parent(&self, ast: NodeId) -> Option<NodeId> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        node.parent
    }

    pub fn get_namespace(&self, ast: NodeId) -> Option<NodeId> {
        let arena = self.arena.read().ok()?;
        let mut current = Some(ast);
        let mut depth = 0u32;
        while let Some(id) = current {
            depth += 1;
            if depth > 512 {
                return None;
            }
            let node = arena.get(id)?;
            if node.kind == AstKind::Namespace {
                return Some(id);
            }
            current = node.parent;
        }
        None
    }

    pub fn get_ns_children(&self, ast: NodeId) -> Option<Vec<NodeId>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let ns = node.as_namespace()?;
        Some(ns.children.children.clone())
    }

    pub fn get_ns_imports(&self, ast: NodeId) -> Option<Vec<NodeId>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let ns = node.as_namespace()?;
        Some(ns.imports.clone())
    }

    pub fn get_class_children(&self, ast: NodeId) -> Option<Vec<NodeId>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let class_data = node.as_class()?;
        Some(class_data.children.children.clone())
    }

    pub fn get_base_children(&self, ast: NodeId) -> Option<Vec<NodeId>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let base = node.as_base()?;
        Some(base.children.children.clone())
    }

    pub fn get_enum_children(&self, ast: NodeId) -> Option<Vec<NodeId>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let enum_data = node.as_enum()?;
        Some(enum_data.children.children.clone())
    }

    pub fn get_fn_children(&self, ast: NodeId) -> Option<Vec<NodeId>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let fn_data = node.as_function()?;
        Some(fn_data.children.children.clone())
    }

    pub fn get_fn_params(&self, ast: NodeId) -> Option<Vec<NodeId>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let fn_data = node.as_function()?;
        Some(fn_data.params.clone())
    }

    pub fn get_conditional_children(&self, ast: NodeId) -> Option<Vec<NodeId>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let cond = node.as_conditional()?;
        Some(cond.children.children.clone())
    }

    pub fn get_base_impl_children(&self, ast: NodeId) -> Option<Vec<NodeId>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let impl_data = node.as_base_implementation()?;
        Some(impl_data.children.children.clone())
    }

    pub fn get_block_children(&self, ast: NodeId) -> Option<Vec<NodeId>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        if let Some(block) = node.as_block() {
            return Some(block.children.clone());
        }
        if let Some(ns) = node.as_namespace() {
            return Some(ns.children.children.clone());
        }
        if let Some(class_data) = node.as_class() {
            return Some(class_data.children.children.clone());
        }
        if let Some(base) = node.as_base() {
            return Some(base.children.children.clone());
        }
        if let Some(fn_data) = node.as_function() {
            return Some(fn_data.children.children.clone());
        }
        if let Some(cond) = node.as_conditional() {
            return Some(cond.children.children.clone());
        }
        if let Some(impl_data) = node.as_base_implementation() {
            return Some(impl_data.children.children.clone());
        }
        None
    }

    pub fn get_variable_data(&self, ast: NodeId) -> Option<(Option<DataType>, Option<NodeId>)> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let var = node.as_variable()?;
        Some((var.data_type.clone(), var.initial_value))
    }

    pub fn get_expression_data(
        &self,
        ast: NodeId,
    ) -> Option<(Option<NodeId>, Option<NodeId>, Option<crate::ast::AstOp>)> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let e = node.as_expression()?;
        Some((e.left, e.right, e.operator))
    }

    pub fn get_function_call_data(
        &self,
        ast: NodeId,
    ) -> Option<(Option<NodeId>, Option<crate::ast::FunctionId>, Vec<NodeId>)> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let call = node.as_function_call()?;
        Some((
            call.tagged,
            call.function_identifier.clone(),
            call.arguments.clone(),
        ))
    }

    pub fn get_conditional(&self, ast: NodeId) -> Option<(Option<NodeId>, Option<NodeId>)> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let cond = node.as_conditional()?;
        Some((cond.condition, cond.branch))
    }

    pub fn get_directive_kind(&self, ast: NodeId) -> Option<crate::ast::DirectiveKind> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let dir = node.as_directive()?;
        Some(dir.kind)
    }

    pub fn get_directive_arg1(&self, ast: NodeId) -> Option<Option<NodeId>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let dir = node.as_directive()?;
        Some(dir.arg1)
    }

    pub fn get_property_reference(
        &self,
        ast: NodeId,
    ) -> Option<(Option<NodeId>, Option<NodeId>, String)> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let ref_data = node.as_property_reference()?;
        Some((ref_data.head, ref_data.value, ref_data.name.clone()))
    }

    // ── Namespace resolution ──────────────────────────────────────────

    pub fn resolve_namespace(&mut self, ast: NodeId) {
        if self.is_resolved(ast) {
            return;
        }

        self.push_context_for_ast(ast);

        let old_namespace = self.current_namespace;
        self.current_namespace = Some(ast);

        let (ns_children, ns_imports) = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                _ => return,
            };
            let node = match arena.get(ast) {
                Some(n) => n,
                _ => return,
            };
            let ns = match node.as_namespace() {
                Some(n) => n,
                _ => return,
            };
            (ns.children.children.clone(), ns.imports.clone())
        };

        for &imported in &ns_imports {
            self.resolve_namespace(imported);
        }

        for &child in &ns_children {
            let kind = self.get_kind(child);
            let Some(kind) = kind else { continue };

            match kind {
                AstKind::BaseDeclaration => {
                    self.resolve_base(child);
                    if let Some(ctx) = self.current_context_mut() {
                        ctx.add_type(child);
                    }
                }
                AstKind::ClassDeclaration => {
                    self.resolve_class(child);
                    if let Some(ctx) = self.current_context_mut() {
                        ctx.add_type(child);
                    }
                }
                AstKind::FunctionDeclaration => {
                    self.resolve_function_declaration(child);
                    if let Some(ctx) = self.current_context_mut() {
                        ctx.add_function(child);
                    }
                }
                AstKind::VariableDeclaration => {
                    self.resolve_variable_declaration(child);
                    if let Some(ctx) = self.current_context_mut() {
                        ctx.add_value(child);
                    }
                }
                AstKind::AttributeDeclaration => {
                    self.resolve_attribute(child);
                    if let Some(ctx) = self.current_context_mut() {
                        ctx.add_type(child);
                    }
                }
                AstKind::EnumDeclaration => {
                    self.resolve_enum(child);
                    if let Some(ctx) = self.current_context_mut() {
                        ctx.add_type(child);
                    }
                }
                AstKind::Namespace => {
                    self.resolve_namespace(child);
                    if let Some(ctx) = self.current_context_mut() {
                        ctx.add_namespace(child);
                    }
                }
                _ => {}
            }
        }

        self.current_namespace = old_namespace;
        self.set_resolved(ast);
        self.pop_context();
    }

    pub fn resolve_attribute(&mut self, ast: NodeId) {
        let children = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                _ => return,
            };
            let node = match arena.get(ast) {
                Some(n) => n,
                _ => return,
            };
            match node.as_class() {
                Some(c) => c.children.children.clone(),
                None => return,
            }
        };

        for &child in &children {
            if self.get_kind(child) == Some(AstKind::VariableDeclaration) {
                self.resolve_variable_declaration(child);
            }
        }
    }

    pub fn resolve_generic_template(&mut self, template_list: &[DataType]) {
        for entry in template_list {
            self.resolve_generic_type(entry);
        }
    }

    pub fn is_void_type(&self, data_type: Option<&DataType>) -> bool {
        data_type.map_or(true, |dt| dt.typename == "std::lmk::base::fn")
    }
}

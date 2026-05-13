use super::LmkAstResolver;
use crate::ast::{AstKind, AstValue, DataType, NodeId, ValueType};
use crate::parser::types::ResolvedContext;

impl LmkAstResolver {
    pub fn get_type_by_name(&self, _name: &str) -> Option<NodeId> {
        None
    }

    pub fn resolve_namespace(&mut self, _ast: NodeId) {}

    pub fn resolve_attribute(&mut self, _ast: NodeId) {}

    pub fn resolve_generic_template(&mut self, _template: &[DataType]) {}

    pub fn is_void_type(&self, data_type: Option<&DataType>) -> bool {
        data_type.is_none()
    }

    pub fn fail_void_type(&self, _ast: NodeId) {}

    pub fn report_invalid_assignment(&self, _ast: NodeId, _expected: &DataType, _found: &DataType) {
    }

    pub fn report_null_value(&self, _ast: NodeId) {}

    pub fn get_typename(&self, ast: NodeId) -> String {
        self.get_data_type(ast)
            .map(|data_type| data_type.typename)
            .unwrap_or_default()
    }

    pub fn get_item_value_type(&self, data_type: &DataType) -> ValueType {
        let Some(type_id) = data_type.type_data else {
            return data_type.value_type;
        };

        let Ok(arena) = self.arena.read() else {
            return data_type.value_type;
        };
        let Some(node) = arena.get(type_id) else {
            return data_type.value_type;
        };
        match node.kind {
            AstKind::TupleType => ValueType::Tuple,
            AstKind::GenericType => ValueType::Generic,
            AstKind::FunctionalType => ValueType::Functional,
            AstKind::TypeAlias => ValueType::Object,
            _ => ValueType::Object,
        }
    }

    pub fn get_namespace(&self, ast: NodeId) -> Option<NodeId> {
        let arena = self.arena.read().ok()?;
        let mut current = Some(ast);
        while let Some(id) = current {
            let node = arena.get(id)?;
            if node.kind == AstKind::Namespace {
                return Some(id);
            }
            current = node.parent;
        }
        self.current_namespace
    }

    pub fn get_parent_function(&self, ast: NodeId) -> Option<NodeId> {
        let arena = self.arena.read().ok()?;
        let mut current = Some(ast);
        while let Some(id) = current {
            let node = arena.get(id)?;
            if node.kind == AstKind::FunctionDeclaration {
                return Some(id);
            }
            current = node.parent;
        }
        None
    }

    pub fn set_data_type(&self, ast: NodeId, data_type: DataType) {
        let Ok(mut arena) = self.arena.write() else {
            return;
        };
        let Some(node) = arena.get_mut(ast) else {
            return;
        };
        match &mut node.value {
            AstValue::Identifier(identifier) => identifier.data_type = Some(data_type),
            AstValue::Expression(expression) => expression.data_type = Some(data_type),
            AstValue::Function(function) => function.return_type = Some(data_type),
            AstValue::Variable(variable) => variable.data_type = Some(data_type),
            AstValue::FunctionCall(call) => call.data_type = Some(data_type),
            AstValue::ObjectLiteral(object) => object.data_type = Some(data_type),
            AstValue::EnumVariant(variant) => variant.data_type = Some(data_type),
            _ => {}
        }
    }

    pub fn push_context_for_ast(&mut self, ast: NodeId) {
        let mut ctx = ResolvedContext::default();
        ctx.add_value(ast);
        self.push_context(ctx);
    }

    pub fn get_type_by_alias(&self, alias: &str) -> Option<super::LmkTypeMetadata> {
        self.type_alias_map.get(alias).cloned()
    }
}

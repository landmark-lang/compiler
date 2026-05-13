use super::LmkAstResolver;
use crate::ast::{DataType, NodeId, ValueType};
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

    pub fn get_typename(&self, _ast: NodeId) -> String {
        String::new()
    }

    pub fn get_item_value_type(&self, _data_type: &DataType) -> ValueType {
        ValueType::Unknown
    }

    pub fn get_namespace(&self, _ast: NodeId) -> Option<NodeId> {
        self.current_namespace
    }

    pub fn get_parent_function(&self, _ast: NodeId) -> Option<NodeId> {
        None
    }

    pub fn set_data_type(&self, _ast: NodeId, _data_type: DataType) {}

    pub fn push_context_for_ast(&mut self, ast: NodeId) {
        let mut ctx = ResolvedContext::default();
        ctx.add_value(ast);
        self.push_context(ctx);
    }

    pub fn get_type_by_alias(&self, alias: &str) -> Option<super::LmkTypeMetadata> {
        self.type_alias_map.get(alias).cloned()
    }
}

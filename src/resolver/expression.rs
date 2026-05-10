use super::LmkAstResolver;
use crate::ast::NodeId;

impl LmkAstResolver {
    pub fn resolve_expression(&mut self, _ast: NodeId) {}
    pub fn resolve_expression_unit(&mut self, _ast: NodeId) {}
    pub fn resolve_value_function(&mut self, _ast: NodeId) {}
    pub fn resolve_binary_expression(&mut self, _ast: NodeId) {}
    pub fn resolve_unary_expression(&mut self, _ast: NodeId) {}
    pub fn resolve_typecast(&mut self, _ast: NodeId) {}
    pub fn resolve_assignment_expression(&mut self, _ast: NodeId) {}
    pub fn resolve_subscript_get(&mut self, _ast: NodeId) {}
    pub fn resolve_subscript_set(&mut self, _ast: NodeId) {}
    pub fn resolve_instance_of(&mut self, _ast: NodeId) {}
    pub fn validate_logical_expression(&mut self, _ast: NodeId) {}
    pub fn validate_math_expression(&mut self, _ast: NodeId) {}
    pub fn resolve_identifier(&mut self, _ast: NodeId) {}
    pub fn resolve_object_reference(&mut self, _ast: NodeId) {}
    pub fn resolve_static_reference(&mut self, _ast: NodeId) {}
    pub fn resolve_tuple_literal(&mut self, _ast: NodeId) {}
    pub fn resolve_array_literal(&mut self, _ast: NodeId) {}
    pub fn resolve_object_literal(&mut self, _ast: NodeId) {}
    pub fn resolve_async(&mut self, _ast: NodeId) {}
    pub fn resolve_async_void(&mut self, _ast: NodeId) {}
}

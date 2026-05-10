use super::LmkAstResolver;
use crate::ast::NodeId;

impl LmkAstResolver {
    pub fn resolve_statement(&mut self, _ast: NodeId) {}
    pub fn resolve_return(&mut self, _ast: NodeId) {}
    pub fn resolve_variable_declaration(&mut self, _ast: NodeId) {}
}

use super::LmkAstResolver;
use crate::ast::NodeId;

impl LmkAstResolver {
    pub fn preprocess(&mut self) {}

    pub fn preprocess_namespace(&mut self, _ast: NodeId) {}

    pub fn resolve_base_implementation(&mut self, _ast: NodeId) {}
}

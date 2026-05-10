use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, DataType, NodeId, ValueType};

#[derive(Debug, Clone, Default)]
pub struct ResolvedContext {
    pub functions: Vec<NodeId>,
    pub types: Vec<NodeId>,
    pub namespaces: Vec<NodeId>,
    pub values: Vec<NodeId>,
}

impl ResolvedContext {
    pub fn add_function(&mut self, node: NodeId) {
        self.functions.push(node);
    }
    pub fn add_type(&mut self, node: NodeId) {
        self.types.push(node);
    }
    pub fn add_namespace(&mut self, node: NodeId) {
        self.namespaces.push(node);
    }
    pub fn add_value(&mut self, node: NodeId) {
        self.values.push(node);
    }
}

impl Parser {
    pub fn parse_data_type(
        &mut self,
        _arena: &mut AstArena,
        _parent: NodeId,
        _context: NodeId,
    ) -> ParseResult<DataType> {
        Ok(DataType {
            type_data: None,
            typename: String::new(),
            value_type: ValueType::Unknown,
            template: None,
            is_reference_type: false,
        })
    }

    pub fn parse_type_identifier(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let id = arena.init_ast(
            AstKind::TypeIdentifier,
            self.file.clone(),
            Some(context),
            Some(parent),
            self.current_span().line,
            self.current_span().column,
        );
        Ok(id)
    }

}

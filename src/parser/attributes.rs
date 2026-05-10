use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, NodeId};

impl Parser {
    /// Stable parity surface for `parseAttribute`.
    pub fn parse_attribute_declaration(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let id = arena.init_ast(
            AstKind::AttributeDeclaration,
            self.file.clone(),
            Some(context),
            Some(parent),
            self.current_span().line,
            self.current_span().column,
        );
        Ok(id)
    }

    /// Stable parity surface for `parseAttributeReferences`.
    pub fn parse_attribute_references(
        &mut self,
        _arena: &mut AstArena,
        _parent: NodeId,
        _context: NodeId,
    ) -> ParseResult<Vec<NodeId>> {
        Ok(Vec::new())
    }
}

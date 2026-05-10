use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, NodeId};

impl Parser {
    /// Stable parity surface for `parseStaticPropertyReference`.
    pub fn parse_static_property_reference(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let id = arena.init_ast(
            AstKind::StaticReference,
            self.file.clone(),
            Some(context),
            Some(parent),
            self.current_span().line,
            self.current_span().column,
        );
        Ok(id)
    }

    /// Stable parity surface for `parseIdentifierExpression`.
    pub fn parse_identifier_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let id = arena.init_ast(
            AstKind::Identifier,
            self.file.clone(),
            Some(context),
            Some(parent),
            self.current_span().line,
            self.current_span().column,
        );
        Ok(id)
    }

    /// Stable parity surface for `parseObjectPropertyReference`.
    pub fn parse_object_property_reference(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        _lhs: NodeId,
    ) -> ParseResult<NodeId> {
        let id = arena.init_ast(
            AstKind::ObjectReference,
            self.file.clone(),
            Some(context),
            Some(parent),
            self.current_span().line,
            self.current_span().column,
        );
        Ok(id)
    }
}

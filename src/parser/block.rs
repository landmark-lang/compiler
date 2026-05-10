use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, AstValue, NodeId};

impl Parser {
    /// Stable parity surface for `parseBlock`.
    pub fn parse_block(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let id = arena.init_ast(
            AstKind::TupleLiteral,
            self.file.clone(),
            Some(context),
            Some(parent),
            self.current_span().line,
            self.current_span().column,
        );
        if let Some(node) = arena.get_mut(id) {
            node.value = AstValue::Block(Box::default());
        }
        Ok(id)
    }

    /// Stable parity surface for `parseStatementInFunction`.
    pub fn parse_statement_in_function(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        self.parse_statement(arena, parent, context)
    }

    /// Stable parity surface for `parseVariableDeclaration`.
    pub fn parse_variable_declaration(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let id = arena.init_ast(
            AstKind::VariableDeclaration,
            self.file.clone(),
            Some(context),
            Some(parent),
            self.current_span().line,
            self.current_span().column,
        );
        Ok(id)
    }
}

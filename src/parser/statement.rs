use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, NodeId};

impl Parser {
    /// Stable parity surface for `parseStatement`.
    pub fn parse_statement(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let id = arena.init_ast(
            AstKind::Expression,
            self.file.clone(),
            Some(context),
            Some(parent),
            self.current_span().line,
            self.current_span().column,
        );
        Ok(id)
    }
}

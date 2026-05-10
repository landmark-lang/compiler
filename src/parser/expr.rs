use super::binding_power::BindingPower;
use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, NodeId};

impl Parser {
    /// Stable parity surface for `parseExpressionUnit`.
    pub fn parse_expression_unit(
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

    /// Stable parity surface for `parseExpressionWith`.
    pub fn parse_expression_with(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        _bp: BindingPower,
    ) -> ParseResult<NodeId> {
        self.parse_expression_unit(arena, parent, context)
    }

    /// Stable parity surface for `parseExpression`.
    pub fn parse_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        self.parse_expression_with(arena, parent, context, BindingPower::Default)
    }
}

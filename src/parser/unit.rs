use super::binding_power::BindingPower;
use super::{ParseResult, Parser};
use crate::ast::{AstArena, NodeId};

impl Parser {
    pub fn parse_unary_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        self.parse_expression_with(arena, parent, context, BindingPower::Prefix)
    }

    pub fn parse_assignment_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        _left: NodeId,
    ) -> ParseResult<NodeId> {
        self.parse_expression_with(arena, parent, context, BindingPower::Assignment)
    }

    pub fn parse_binary_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        _left: NodeId,
    ) -> ParseResult<NodeId> {
        self.parse_expression_with(arena, parent, context, BindingPower::Sum)
    }
}

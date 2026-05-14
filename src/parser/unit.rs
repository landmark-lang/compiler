use super::binding_power::BP_ASSIGNMENT;
use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, NodeId};

impl Parser {
    pub fn parse_unary_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.next().clone();
        self.cursor += 1;
        let right = self.parse_expression_unit(arena, parent, context)?;
        let op = Self::unary_op_for(&token).ok_or_else(|| {
            self.error_at(
                "PARSE-EXPR-003",
                "Expected a unary operator.",
                token.span.clone(),
            )
        })?;

        let id = arena.init_ast(
            AstKind::Expression,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(expr) = arena.get_mut(id).and_then(|node| node.as_expression_mut()) {
            expr.right = Some(right);
            expr.operator = Some(op);
        }
        Ok(id)
    }

    pub fn parse_assignment_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        left: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.next().clone();
        self.cursor += 1;
        let right = self.parse_expression_with(arena, parent, context, BP_ASSIGNMENT)?;
        let op = Self::assignment_op_for(&token).ok_or_else(|| {
            self.error_at(
                "PARSE-EXPR-004",
                "Expected an assignment operator.",
                token.span.clone(),
            )
        })?;

        let id = arena.init_ast(
            AstKind::Expression,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(expr) = arena.get_mut(id).and_then(|node| node.as_expression_mut()) {
            expr.left = Some(left);
            expr.right = Some(right);
            expr.operator = Some(op);
        }
        Ok(id)
    }

    pub fn parse_binary_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        left: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.next().clone();
        let (_, bp) = self.infix_binding_power(token.kind).ok_or_else(|| {
            self.error_at(
                "PARSE-EXPR-005",
                "Expected a binary operator.",
                token.span.clone(),
            )
        })?;
        self.cursor += 1;
        let right = if matches!(
            token.kind,
            crate::model::token::TokenKind::As | crate::model::token::TokenKind::InstanceOf
        ) {
            self.parse_type_identifier(arena, parent, context)?
        } else {
            self.parse_expression_with(arena, parent, context, bp)?
        };
        let op = Self::binary_op_for(&token).ok_or_else(|| {
            self.error_at(
                "PARSE-EXPR-005",
                "Expected a binary operator.",
                token.span.clone(),
            )
        })?;

        let id = arena.init_ast(
            AstKind::Expression,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(expr) = arena.get_mut(id).and_then(|node| node.as_expression_mut()) {
            expr.left = Some(left);
            expr.right = Some(right);
            expr.operator = Some(op);
        }
        Ok(id)
    }
}

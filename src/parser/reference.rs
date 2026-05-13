use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, AstValue, NodeId};
use crate::model::token::TokenKind;

impl Parser {
    /// Stable parity surface for `parseStaticPropertyReference`.
    pub fn parse_static_property_reference(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.next().clone();
        let object = self.parse_type_identifier(arena, parent, context)?;
        self.eat(TokenKind::StaticReference, "a static reference symbol '::'")?;
        let value = self.parse_identifier_expression(arena, parent, context)?;
        let id = arena.init_ast(
            AstKind::StaticReference,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        let value_name = arena
            .get(value)
            .map(|node| node.id.clone())
            .unwrap_or_default();
        if let Some(AstValue::PropertyReference(reference)) =
            arena.get_mut(id).map(|node| &mut node.value)
        {
            reference.head = Some(object);
            reference.value = Some(value);
            reference.name = value_name;
            reference.is_static = true;
        }
        Ok(id)
    }

    /// Stable parity surface for `parseIdentifierExpression`.
    pub fn parse_identifier_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.next().clone();
        if self.peek(1).kind == TokenKind::StaticReference {
            return self.parse_static_property_reference(arena, parent, context);
        }
        if self.peek(1).kind == TokenKind::LParen {
            return self.parse_function_call(arena, parent, context);
        }
        self.cursor += 1;
        let id = arena.init_ast(
            AstKind::Identifier,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(node) = arena.get_mut(id) {
            node.id = token.value.clone();
            node.alias = token.value;
        }
        Ok(id)
    }

    /// Stable parity surface for `parseObjectPropertyReference`.
    pub fn parse_object_property_reference(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        lhs: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::DotClass, "the dot operator '.'")?;
        let value = self.parse_identifier_expression(arena, parent, context)?;
        let id = arena.init_ast(
            AstKind::ObjectReference,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        let value_name = arena
            .get(value)
            .map(|node| node.id.clone())
            .unwrap_or_default();
        if let Some(AstValue::PropertyReference(reference)) =
            arena.get_mut(id).map(|node| &mut node.value)
        {
            reference.head = Some(lhs);
            reference.value = Some(value);
            reference.name = value_name;
        }
        Ok(id)
    }
}

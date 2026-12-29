use super::{ParseResult, Parser};
use crate::ast::{flags, AstArena, AstKind, AstValue, NodeId};
use crate::model::token::TokenKind;

impl Parser {
    pub fn parse_block(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        entity_type: TokenKind,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::LBrace, "a left curly brace '{' to start a block")?;
        let id = arena.init_ast(
            AstKind::TupleLiteral,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(node) = arena.get_mut(id) {
            node.value = AstValue::Block(Box::default());
        }

        while self.next().kind != TokenKind::RBrace {
            let child = match entity_type {
                TokenKind::Enum => {
                    let inherited = arena.get(parent).unwrap().scope & crate::ast::SCOPE_LIBRARY;
                    self.parse_enum_body(arena, parent, context, inherited)?
                }
                _ => self.parse_statement_in_function(arena, parent, context)?,
            };
            if let Some(block) = arena.get_mut(id).and_then(|node| node.as_block_mut()) {
                block.add(child);
            }
        }

        self.eat(TokenKind::RBrace, "a right curly brace '}' to end a block")?;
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

    pub fn parse_variable_declaration(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        self.eat(TokenKind::Let, "the 'let' keyword to declare a variable")?;
        let mut variable_flags = 0;
        if self.next().kind == TokenKind::Mutable {
            self.cursor += 1;
            variable_flags |= flags::MUTABLE;
        }
        let token = self.eat(TokenKind::Identifier, "a variable identifier")?;
        let id = arena.init_ast(
            AstKind::VariableDeclaration,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(node) = arena.get_mut(id) {
            node.id = token.value;
            node.flags |= variable_flags;
        }

        if self.next().kind == TokenKind::Colon {
            self.cursor += 1;
            let data_type = self.parse_data_type(arena, id, context)?;
            if let Some(variable) = arena.get_mut(id).and_then(|node| node.as_variable_mut()) {
                variable.data_type = Some(data_type);
            }
        }

        if self.next().kind == TokenKind::AssignEqual {
            self.cursor += 1;
            let initial_value = self.parse_expression(arena, id, context)?;
            if let Some(variable) = arena.get_mut(id).and_then(|node| node.as_variable_mut()) {
                variable.initial_value = Some(initial_value);
            }
        }

        let has_value = arena
            .get(id)
            .and_then(|node| node.as_variable())
            .map(|variable| variable.data_type.is_some() || variable.initial_value.is_some())
            .unwrap_or(false);
        if !has_value {
            return Err(self.error(
                "PARSE-VAR-001",
                "A variable declaration must have either a type annotation or an initializer.",
            ));
        }

        self.parse_end_of_statement()?;
        Ok(id)
    }
}

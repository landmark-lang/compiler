use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, AstValue, DirectiveKind, NodeId};
use crate::model::token::TokenKind;

impl Parser {
    pub fn parse_statement(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let ast = match self.next().kind {
            TokenKind::Let => self.parse_variable_declaration(arena, parent, context)?,
            TokenKind::Return => {
                let token = self.eat(TokenKind::Return, "the 'return' directive")?;
                let value = if self.next().kind != TokenKind::Semicolon {
                    Some(self.parse_expression(arena, parent, context)?)
                } else {
                    None
                };
                self.parse_end_of_statement()?;
                let id = arena.init_ast(
                    AstKind::Directive,
                    self.file.clone(),
                    Some(context),
                    Some(parent),
                    token.span.line,
                    token.span.column,
                );
                if let Some(AstValue::Directive(directive)) =
                    arena.get_mut(id).map(|node| &mut node.value)
                {
                    directive.kind = DirectiveKind::Return;
                    directive.arg1 = value;
                }
                id
            }
            _ => {
                let ast = self.parse_expression(arena, parent, context)?;
                self.parse_end_of_statement()?;
                ast
            }
        };
        Ok(ast)
    }
}

use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, AstValue, NodeId};
use crate::model::token::TokenKind;

impl Parser {
    /// Stable parity surface for `parseEnumDeclaration`.
    pub fn parse_enum_declaration(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        ast_flags: u32,
        ast_scope: u32,
    ) -> ParseResult<NodeId> {
        self.eat(TokenKind::Enum, "the 'enum' keyword")?;
        let name = self.eat(TokenKind::Identifier, "an enum identifier")?;
        let id = arena.init_ast(
            AstKind::EnumDeclaration,
            self.file.clone(),
            Some(context),
            Some(context),
            name.span.line,
            name.span.column,
        );
        if let Some(node) = arena.get_mut(id) {
            node.id = name.value;
            node.flags = ast_flags;
            node.scope = ast_scope;
        }
        if self.next().kind == TokenKind::LBracket {
            let generics = self.parse_generic_template(arena, id, context)?;
            if let Some(node) = arena.get_mut(id) {
                if let AstValue::Enum(ref mut enum_data) = node.value {
                    enum_data.generic_template = Some(Box::new(generics));
                }
            }
        }
        Ok(id)
    }

    /// Stable parity surface for `parseEnumVariant`.
    pub fn parse_enum_variant(
        &mut self,
        arena: &mut AstArena,
        parent_enum: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Identifier, "an enum variant identifier")?;
        let id = arena.init_ast(
            AstKind::EnumVariant,
            self.file.clone(),
            arena.get(parent_enum).and_then(|n| n.context),
            Some(parent_enum),
            token.span.line,
            token.span.column,
        );
        if let Some(node) = arena.get_mut(id) {
            node.id = token.value;
            node.value = AstValue::EnumVariant(Box::default());
        }
        Ok(id)
    }

    /// Stable parity surface for `parseEnumBody`.
    pub fn parse_enum_body(
        &mut self,
        _arena: &mut AstArena,
        enum_id: NodeId,
        _context: NodeId,
        _scope: u32,
    ) -> ParseResult<NodeId> {
        Ok(enum_id)
    }
}

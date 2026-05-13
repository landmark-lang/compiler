use super::{ParseResult, Parser};
use crate::ast::AstNode;
use crate::ast::{scope, AstArena, AstKind, AstValue, NodeId};
use crate::model::token::TokenKind;

impl Parser {
    // ── Base implementation ───────────────────────────────────────────────────

    /// Parse a `impl SomeBase;` statement.  Mirrors `parseBaseImplementation`.
    pub fn parse_base_implementation(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        ast_flags: u32,
        ast_scope: u32,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Implement, "the 'impl' token")?;

        let id = arena.init_ast(
            AstKind::BaseImplementation,
            self.file.clone(),
            Some(context),
            Some(context),
            token.span.line,
            token.span.column,
        );
        {
            let node = arena.get_mut(id).unwrap();
            node.scope = ast_scope;
            node.flags = ast_flags;
        }
        Ok(id)
    }

    // ── Base declaration ──────────────────────────────────────────────────────

    /// Parse a `base Foo { … }` declaration.  Mirrors `parseBaseDeclaration`.
    pub fn parse_base_declaration(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        ast_flags: u32,
        ast_scope: u32,
    ) -> ParseResult<NodeId> {
        self.eat(TokenKind::Base, "the 'base' keyword")?;
        let token = self.eat(
            TokenKind::Identifier,
            "a valid identifier for the base name",
        )?;

        // Class-level modifiers are illegal on a base declaration.
        if (ast_scope & scope::PUBLIC != 0)
            || (ast_scope & scope::EXCLUSIVE != 0)
            || (ast_scope & scope::CLASSIFIED != 0)
        {
            return Err(self.error(
                "PARSE-BASE-001",
                "A base cannot be annotated with any class-level modifiers.",
            ));
        }

        // Reserved-identifier check.
        if !AstNode::is_legal_identifier(&token.value) {
            let ctx_alias = arena
                .get(context)
                .map(|n| n.alias.clone())
                .unwrap_or_default();
            let expected = AstNode::expected_location(&token.value);
            if ctx_alias != expected {
                return Err(self.error(
                    "PARSE-BASE-002",
                    format!(
                        "Illegal identifier '{}'. Reserved for '{}'.",
                        token.value, expected
                    ),
                ));
            }
        }

        let id = arena.init_ast(
            AstKind::BaseDeclaration,
            self.file.clone(),
            Some(context),
            Some(context),
            token.span.line,
            token.span.column,
        );
        {
            let ctx_alias = arena
                .get(context)
                .map(|n| n.alias.clone())
                .unwrap_or_default();
            let ctx_kind = arena
                .get(context)
                .map(|n| n.kind)
                .unwrap_or(AstKind::Namespace);
            let node = arena.get_mut(id).unwrap();
            node.id = token.value.clone();
            node.alias = node.compute_alias(
                &ctx_alias,
                ctx_kind,
                (ast_flags & crate::ast::flags::STATIC) != 0,
            );
            node.scope = ast_scope;
            node.flags = ast_flags;
            if let AstValue::Base(ref mut base) = node.value {
                base.identifier = token.value;
            }
        }
        if self.next().kind == TokenKind::LBracket {
            let generics = self.parse_generic_template(arena, id, context)?;
            if let Some(node) = arena.get_mut(id) {
                if let AstValue::Base(ref mut base) = node.value {
                    base.generic_template = Some(Box::new(generics));
                }
            }
        }
        if self.next().kind == TokenKind::LBrace {
            self.eat(TokenKind::LBrace, "a left curly brace for a base body")?;
            while self.next().kind != TokenKind::RBrace {
                let (flags, scope) = self.eat_modifiers(arena.get(id).map(|node| node.kind))?;
                let child = self.parse_function_declaration(arena, context, id, flags, scope)?;
                if let Some(base) = arena.get_mut(id).and_then(|node| node.as_base_mut()) {
                    base.children.add(child);
                }
            }
            self.eat(TokenKind::RBrace, "a right curly brace for a base body")?;
        }
        Ok(id)
    }
}

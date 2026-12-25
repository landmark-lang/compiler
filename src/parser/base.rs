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
        let target = self.parse_data_type(arena, id, context)?;
        if self.next().kind == TokenKind::Semicolon {
            self.cursor += 1;
            return Ok(id);
        }
        let (base, class) = if self.next().kind == TokenKind::For {
            self.cursor += 1;
            (Some(target), self.parse_data_type(arena, id, context)?)
        } else {
            (None, target)
        };
        let imp = arena
            .get_mut(id)
            .unwrap()
            .as_base_implementation_mut()
            .unwrap();
        imp.class = Some(class);
        imp.base = base;
        self.eat(TokenKind::LBrace, "implementation body")?;
        while self.next().kind != TokenKind::RBrace {
            let attrs = self.attributes()?;
            let (flags, scope) = self.eat_modifiers(Some(AstKind::ClassDeclaration))?;
            // Namespace visibility on the implementation applies to every member.
            let method =
                self.parse_function_declaration(arena, context, id, flags, scope | ast_scope)?;
            arena.get_mut(method).unwrap().attributes = attrs;
            arena
                .get_mut(id)
                .unwrap()
                .as_base_implementation_mut()
                .unwrap()
                .children
                .add(method);
        }
        self.cursor += 1;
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
        self.validate_base_scope(ast_scope)?;
        self.validate_base_identifier(arena, context, &token.value)?;

        let id = self.init_base_node(arena, context, ast_flags, ast_scope, token);
        if self.next().kind == TokenKind::LBracket {
            let generics = self.parse_generic_template(arena, id, context)?;
            if let Some(node) = arena.get_mut(id) {
                if let AstValue::Base(ref mut base) = node.value {
                    base.generic_template = Some(Box::new(generics));
                }
            }
        }
        self.parse_base_body(arena, context, id)?;
        Ok(id)
    }

    fn validate_base_scope(&mut self, ast_scope: u32) -> ParseResult<()> {
        if (ast_scope & scope::PUBLIC != 0)
            || (ast_scope & scope::EXCLUSIVE != 0)
            || (ast_scope & scope::CLASSIFIED != 0)
        {
            return Err(self.error(
                "PARSE-BASE-001",
                "A base cannot be annotated with any class-level modifiers.",
            ));
        }
        Ok(())
    }

    fn validate_base_identifier(
        &mut self,
        arena: &AstArena,
        context: NodeId,
        identifier: &str,
    ) -> ParseResult<()> {
        if !AstNode::is_legal_identifier(identifier) {
            let ctx_alias = arena
                .get(context)
                .map(|n| n.alias.clone())
                .unwrap_or_default();
            let expected = AstNode::expected_location(identifier);
            if ctx_alias != expected {
                return Err(self.error(
                    "PARSE-BASE-002",
                    format!(
                        "Illegal identifier '{}'. Reserved for '{}'.",
                        identifier, expected
                    ),
                ));
            }
        }
        Ok(())
    }

    fn init_base_node(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        ast_flags: u32,
        ast_scope: u32,
        token: crate::model::token::Token,
    ) -> NodeId {
        let id = arena.init_ast(
            AstKind::BaseDeclaration,
            self.file.clone(),
            Some(context),
            Some(context),
            token.span.line,
            token.span.column,
        );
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
        id
    }

    fn parse_base_body(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        base_id: NodeId,
    ) -> ParseResult<()> {
        if self.next().kind != TokenKind::LBrace {
            return Ok(());
        }

        self.eat(TokenKind::LBrace, "a left curly brace for a base body")?;
        while self.next().kind != TokenKind::RBrace {
            let attrs = self.attributes()?;
            let (flags, scope) = self.eat_modifiers(arena.get(base_id).map(|node| node.kind))?;

            if scope & scope::EXCLUSIVE != 0 {
                let parse_error = self.error(
                    "PARSE-BASE-003",
                    "Members of a base cannot be annotated with the 'exclusive' modifier.",
                );
                self.emit_error(parse_error);
            }

            let child = self.parse_function_declaration(arena, context, base_id, flags, scope)?;
            arena.get_mut(child).unwrap().attributes = attrs;
            if let Some(base) = arena.get_mut(base_id).and_then(|node| node.as_base_mut()) {
                base.children.add(child);
            }
        }
        self.eat(TokenKind::RBrace, "a right curly brace for a base body")?;
        Ok(())
    }
}

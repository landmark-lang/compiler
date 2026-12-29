use super::{ParseResult, Parser};
use crate::ast::{scope, AstArena, AstKind, AstNode, AstValue, NodeId, SymbolType};
use crate::model::token::TokenKind;

impl Parser {
    /// Parse a `class Foo { … }` declaration.  Mirrors `parseClassDeclaration`.
    pub fn parse_class_declaration(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        ast_flags: u32,
        ast_scope: u32,
    ) -> ParseResult<NodeId> {
        self.eat(TokenKind::Class, "the 'class' keyword")?;
        let token = self.parse_class_name_token()?;
        self.validate_class_scope(ast_scope)?;
        self.validate_class_identifier(arena, context, &token.value)?;
        let id = self.init_class_node(arena, context, ast_flags, ast_scope, token);
        if self.next().kind == TokenKind::LBracket {
            let generics = self.parse_generic_template(arena, id, context)?;
            if let Some(node) = arena.get_mut(id) {
                if let AstValue::Class(ref mut cls) = node.value {
                    cls.generic_template = Some(Box::new(generics));
                }
            }
        }
        self.parse_class_body(arena, id, context)?;
        Ok(id)
    }

    fn parse_class_name_token(&mut self) -> ParseResult<crate::model::token::Token> {
        let kind = self.next().kind;
        match kind {
            TokenKind::Function => self.eat(TokenKind::Function, "class name"),
            TokenKind::Tuple => self.eat(TokenKind::Tuple, "class name"),
            _ => self.eat(
                TokenKind::Identifier,
                "a valid identifier for the class name",
            ),
        }
    }

    fn validate_class_scope(&mut self, ast_scope: u32) -> ParseResult<()> {
        if (ast_scope & scope::PUBLIC != 0)
            || (ast_scope & scope::EXCLUSIVE != 0)
            || (ast_scope & scope::CLASSIFIED != 0)
        {
            return Err(self.error(
                "PARSE-CLASS-001",
                "A class cannot be annotated with any class-level modifiers.",
            ));
        }
        Ok(())
    }

    fn validate_class_identifier(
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
                    "PARSE-CLASS-002",
                    format!(
                        "Illegal identifier '{}'. Reserved for '{}'.",
                        identifier, expected
                    ),
                ));
            }
        }
        Ok(())
    }

    fn init_class_node(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        ast_flags: u32,
        ast_scope: u32,
        token: crate::model::token::Token,
    ) -> NodeId {
        let id = arena.init_ast(
            AstKind::ClassDeclaration,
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
        if let AstValue::Class(ref mut cls) = node.value {
            cls.identifier = token.value;
        }
        id
    }

    fn parse_class_body(
        &mut self,
        arena: &mut AstArena,
        class_id: NodeId,
        context: NodeId,
    ) -> ParseResult<()> {
        if self.next().kind != TokenKind::LBrace {
            return Ok(());
        }

        self.eat(TokenKind::LBrace, "a left curly brace for a class body")?;
        // Inference can expose a value without spelling the name of its class.
        let inherited = arena.get(class_id).unwrap().scope & scope::LIBRARY;
        while self.next().kind != TokenKind::RBrace {
            let child = self.parse_class_body_item(arena, class_id, context, inherited)?;
            self.attach_class_child(arena, class_id, child);
        }
        self.eat(TokenKind::RBrace, "a right curly brace for a class body")?;
        Ok(())
    }

    fn attach_class_child(&mut self, arena: &mut AstArena, class_id: NodeId, child: NodeId) {
        let is_field = arena.get(child).map(|node| node.kind) == Some(AstKind::VariableDeclaration);
        if let Some(class_data) = arena.get_mut(class_id).and_then(|node| node.as_class_mut()) {
            class_data.children.add(child);
            if is_field {
                class_data.fields += 1;
            }
        }
    }

    fn parse_class_body_item(
        &mut self,
        arena: &mut AstArena,
        class_id: NodeId,
        context: NodeId,
        passed_scope: u32,
    ) -> ParseResult<NodeId> {
        let attrs = self.attributes()?;
        let (flags, scope) = self.eat_modifiers(arena.get(class_id).map(|node| node.kind))?;
        let ast = if self.next().kind == TokenKind::Identifier {
            self.parse_field_declaration(arena, class_id, context)?
        } else {
            self.parse_function_declaration(arena, context, class_id, flags, scope | passed_scope)?
        };
        if let Some(node) = arena.get_mut(ast) {
            node.attributes = attrs;
            node.flags |= flags;
            node.scope |= scope | passed_scope;
        }
        Ok(ast)
    }

    fn parse_field_declaration(
        &mut self,
        arena: &mut AstArena,
        class_id: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Identifier, "a class field identifier")?;
        self.eat(TokenKind::Colon, "a colon before a class field type")?;
        let data_type = self.parse_data_type(arena, class_id, context)?;
        self.parse_end_of_statement()?;

        let id = arena.init_ast(
            AstKind::VariableDeclaration,
            self.file.clone(),
            Some(context),
            Some(class_id),
            token.span.line,
            token.span.column,
        );
        let class_alias = arena
            .get(class_id)
            .map(|node| node.alias.clone())
            .unwrap_or_default();
        if let Some(node) = arena.get_mut(id) {
            node.id = token.value;
            node.alias = format!("{}.{}", class_alias, node.id);
            node.symbol_type = SymbolType::Field;
            if let Some(variable) = node.as_variable_mut() {
                variable.data_type = Some(data_type);
            }
        }
        Ok(id)
    }
}

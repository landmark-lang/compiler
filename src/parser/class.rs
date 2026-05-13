use super::{ParseResult, Parser};
use crate::ast::{scope, AstArena, AstKind, AstNode, AstValue, NodeId};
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

        // The class name may be a reserved keyword in special positions
        // (e.g. `class fn` or `class tuple`).
        let token = {
            let kind = self.next().kind;
            match kind {
                TokenKind::Function => self.eat(TokenKind::Function, "class name")?,
                TokenKind::Tuple => self.eat(TokenKind::Tuple, "class name")?,
                _ => self.eat(
                    TokenKind::Identifier,
                    "a valid identifier for the class name",
                )?,
            }
        };

        // Class-level modifiers are illegal on a class declaration.
        if (ast_scope & scope::PUBLIC != 0)
            || (ast_scope & scope::EXCLUSIVE != 0)
            || (ast_scope & scope::CLASSIFIED != 0)
        {
            return Err(self.error(
                "PARSE-CLASS-001",
                "A class cannot be annotated with any class-level modifiers.",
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
                    "PARSE-CLASS-002",
                    format!(
                        "Illegal identifier '{}'. Reserved for '{}'.",
                        token.value, expected
                    ),
                ));
            }
        }

        let id = arena.init_ast(
            AstKind::ClassDeclaration,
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
            if let AstValue::Class(ref mut cls) = node.value {
                cls.identifier = token.value;
            }
        }
        if self.next().kind == TokenKind::LBracket {
            let generics = self.parse_generic_template(arena, id, context)?;
            if let Some(node) = arena.get_mut(id) {
                if let AstValue::Class(ref mut cls) = node.value {
                    cls.generic_template = Some(Box::new(generics));
                }
            }
        }
        Ok(id)
    }
}

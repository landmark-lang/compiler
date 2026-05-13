use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, AstValue, FunctionId, NodeId};
use crate::model::token::TokenKind;

impl Parser {
    /// Parse a `fn name(…)` declaration stub (signature only; body parsing is
    /// deferred to a later milestone).  Mirrors `parseFunctionDeclaration`.
    pub fn parse_function_declaration(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        parent: NodeId,
        ast_flags: u32,
        ast_scope: u32,
    ) -> ParseResult<NodeId> {
        self.eat(TokenKind::Function, "the 'fn' keyword")?;
        let token = self.eat(
            TokenKind::Identifier,
            "a valid identifier for the function name",
        )?;

        let id = arena.init_ast(
            AstKind::FunctionDeclaration,
            self.file.clone(),
            Some(context),
            Some(parent),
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
            if let AstValue::Function(ref mut func) = node.value {
                func.identifier = Some(FunctionId {
                    tag: token.value,
                    signature: String::new(),
                    generics: None,
                    is_constructor_invocation: false,
                    params: Vec::new(),
                });
            }
        }
        if self.next().kind == TokenKind::LBracket {
            let generics = self.parse_generic_template(arena, id, context)?;
            if let Some(node) = arena.get_mut(id) {
                if let AstValue::Function(ref mut func) = node.value {
                    if let Some(identifier) = func.identifier.as_mut() {
                        identifier.generics = Some(Box::new(generics.clone()));
                    }
                    func.generic_template = Some(Box::new(generics));
                }
            }
        }
        Ok(id)
    }
}

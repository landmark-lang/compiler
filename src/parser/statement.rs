use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, AstValue, DirectiveKind, NodeId};
use crate::model::token::TokenKind;

impl Parser {
    /// Nodes are allocated consecutively while a body is parsed. Mark its
    /// expressions for the arena-wide folder without granting unsafe access
    /// to callbacks nested in it. Nested ranges already marked are harmless.
    pub(super) fn mark_opaque(&self, arena: &mut AstArena, start: usize) {
        for i in start..arena.len() {
            let node = arena.get_mut(i).unwrap();
            if node.as_expression().is_some() {
                node.flags |= crate::ast::flags::OPAQUE;
            }
        }
    }

    pub fn parse_statement(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        // Only a statement can introduce assembly. Leave method names alone.
        if self.next().kind == TokenKind::Identifier
            && self.next().value == "asm"
            && (self.peek(1).kind == TokenKind::LParen || self.peek(1).value == "volatile")
        {
            return self.parse_assembly(arena, parent, context);
        }
        // A named lifetime is a lexical declaration. Keep "lifetime"
        // contextual so existing identifiers and method names remain legal.
        if self.next().kind == TokenKind::Identifier
            && self.next().value == "lifetime"
            && self.peek(1).kind == TokenKind::Identifier
        {
            self.cursor += 1;
            let token = self.eat(TokenKind::Identifier, "a lifetime name")?;
            self.parse_end_of_statement()?;
            let id = arena.init_ast(
                AstKind::VariableDeclaration,
                self.file.clone(),
                Some(context),
                Some(parent),
                token.span.line,
                token.span.column,
            );
            let node = arena.get_mut(id).unwrap();
            node.flags |= crate::ast::FLAG_LIFETIME;
            node.id = token.value;
            return Ok(id);
        }
        match self.next().kind {
            TokenKind::Unsafe if self.peek(1).kind == TokenKind::LBrace => {
                self.cursor += 1;
                let block = self.parse_block(arena, parent, context, TokenKind::Unsafe)?;
                arena.get_mut(block).unwrap().kind = AstKind::UnsafeBlock;
                self.mark_opaque(arena, block);
                Ok(block)
            }
            TokenKind::Comptime if self.peek(1).kind == TokenKind::LBrace => {
                self.cursor += 1;
                let block = self.parse_block(arena, parent, context, TokenKind::Comptime)?;
                arena.get_mut(block).unwrap().kind = AstKind::CompileTime;
                Ok(block)
            }
            TokenKind::Comptime if self.peek(1).kind == TokenKind::Let => {
                self.cursor += 1;
                let id = self.parse_variable_declaration(arena, parent, context)?;
                arena.get_mut(id).unwrap().flags |= crate::ast::FLAG_COMPTIME;
                Ok(id)
            }
            TokenKind::Let => self.parse_variable_declaration(arena, parent, context),
            TokenKind::Return => self.parse_return_directive(arena, parent, context),
            TokenKind::While => self.parse_while_statement(arena, parent, context),
            TokenKind::If => self.parse_if_statement(arena, parent, context),
            TokenKind::When => {
                let tok = self.next().clone();
                self.cursor += 1;
                let id = arena.init_ast(
                    AstKind::When,
                    self.file.clone(),
                    Some(context),
                    Some(parent),
                    tok.span.line,
                    tok.span.column,
                );
                let test = self.parse_expression(arena, id, context)?;
                self.set_conditional_condition(arena, id, test);
                match self.next().kind {
                    TokenKind::LBrace => self.set_conditional_children_from_block(
                        arena,
                        id,
                        context,
                        TokenKind::When,
                    )?,
                    TokenKind::Semicolon => self.cursor += 1,
                    _ => {
                        let child = self.parse_statement(arena, id, context)?;
                        arena
                            .get_mut(id)
                            .unwrap()
                            .as_conditional_mut()
                            .unwrap()
                            .children
                            .add(child);
                    }
                }
                Ok(id)
            }
            TokenKind::Forever => self.parse_forever_statement(arena, parent, context),
            TokenKind::Break => self.parse_break_directive(arena, parent, context),
            TokenKind::Continue => self.parse_continue_directive(arena, parent, context),
            TokenKind::Defer => self.parse_defer_statement(arena, parent, context),
            _ => self.parse_expression_statement(arena, parent, context),
        }
    }

    fn parse_return_directive(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Return, "the 'return' directive")?;
        let value = if self.next().kind != TokenKind::Semicolon {
            Some(self.parse_expression(arena, parent, context)?)
        } else {
            None
        };
        self.parse_end_of_statement()?;
        let id =
            self.init_directive_node(arena, parent, context, token.span.line, token.span.column);
        if let Some(AstValue::Directive(directive)) = arena.get_mut(id).map(|node| &mut node.value)
        {
            directive.kind = DirectiveKind::Return;
            directive.arg1 = value;
        }
        Ok(id)
    }

    fn parse_expression_statement(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let ast = self.parse_expression(arena, parent, context)?;
        self.parse_end_of_statement()?;
        Ok(ast)
    }

    fn init_directive_node(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        line: u32,
        column: u32,
    ) -> NodeId {
        arena.init_ast(
            AstKind::Directive,
            self.file.clone(),
            Some(context),
            Some(parent),
            line,
            column,
        )
    }

    // ── Control-flow statement parsers ───────────────────────────────────────

    fn parse_while_statement(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::While, "the 'while' keyword")?;
        let id = arena.init_ast(
            AstKind::While,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        let condition = self.parse_expression(arena, id, context)?;
        if let Some(cond) = arena.get_mut(id).and_then(|n| n.as_conditional_mut()) {
            cond.condition = Some(condition);
        }
        let block = self.parse_block(arena, id, context, TokenKind::While)?;
        let children = arena
            .get(block)
            .and_then(|n| n.as_block())
            .map(|b| b.children.clone())
            .unwrap_or_default();
        if let Some(cond) = arena.get_mut(id).and_then(|n| n.as_conditional_mut()) {
            cond.children.children = children;
        }
        Ok(id)
    }

    fn parse_if_statement(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::If, "the 'if' keyword")?;
        let id = arena.init_ast(
            AstKind::If,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        let condition = self.parse_expression(arena, id, context)?;
        self.set_conditional_condition(arena, id, condition);
        self.set_conditional_children_from_block(arena, id, context, TokenKind::If)?;
        self.parse_optional_else_branch(arena, parent, context, id)?;
        Ok(id)
    }

    fn parse_optional_else_branch(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        if_id: NodeId,
    ) -> ParseResult<()> {
        if self.next().kind != TokenKind::Else {
            return Ok(());
        }

        self.cursor += 1;
        let else_branch = if self.next().kind == TokenKind::If {
            self.parse_if_statement(arena, parent, context)?
        } else {
            self.parse_else_block(arena, parent, context)?
        };
        if let Some(cond) = arena.get_mut(if_id).and_then(|n| n.as_conditional_mut()) {
            cond.branch = Some(else_branch);
        }

        Ok(())
    }

    fn parse_else_block(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let else_tok = self.next().clone();
        let else_id = arena.init_ast(
            AstKind::Else,
            self.file.clone(),
            Some(context),
            Some(parent),
            else_tok.span.line,
            else_tok.span.column,
        );
        self.set_conditional_children_from_block(arena, else_id, context, TokenKind::Else)?;
        Ok(else_id)
    }

    fn set_conditional_condition(&mut self, arena: &mut AstArena, id: NodeId, condition: NodeId) {
        if let Some(cond) = arena.get_mut(id).and_then(|n| n.as_conditional_mut()) {
            cond.condition = Some(condition);
        }
    }

    fn set_conditional_children_from_block(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
        entity_type: TokenKind,
    ) -> ParseResult<()> {
        let block = self.parse_block(arena, id, context, entity_type)?;
        let children = arena
            .get(block)
            .and_then(|n| n.as_block())
            .map(|b| b.children.clone())
            .unwrap_or_default();
        if let Some(cond) = arena.get_mut(id).and_then(|n| n.as_conditional_mut()) {
            cond.children.children = children;
        }
        Ok(())
    }

    fn parse_forever_statement(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Forever, "the 'forever' keyword")?;
        let id = arena.init_ast(
            AstKind::Forever,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        let block = self.parse_block(arena, id, context, TokenKind::Forever)?;
        let children = arena
            .get(block)
            .and_then(|n| n.as_block())
            .map(|b| b.children.clone())
            .unwrap_or_default();
        if let Some(cond) = arena.get_mut(id).and_then(|n| n.as_conditional_mut()) {
            cond.children.children = children;
        }
        Ok(id)
    }

    fn parse_break_directive(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Break, "the 'break' keyword")?;
        self.parse_end_of_statement()?;
        let id = arena.init_ast(
            AstKind::Directive,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(AstValue::Directive(d)) = arena.get_mut(id).map(|n| &mut n.value) {
            d.kind = DirectiveKind::Break;
        }
        Ok(id)
    }

    fn parse_continue_directive(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Continue, "the 'continue' keyword")?;
        self.parse_end_of_statement()?;
        let id = arena.init_ast(
            AstKind::Directive,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(AstValue::Directive(d)) = arena.get_mut(id).map(|n| &mut n.value) {
            d.kind = DirectiveKind::Continue;
        }
        Ok(id)
    }

    fn parse_defer_statement(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Defer, "the 'defer' keyword")?;
        let expr = self.parse_expression(arena, parent, context)?;
        self.parse_end_of_statement()?;
        let id = arena.init_ast(
            AstKind::Directive,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(AstValue::Directive(d)) = arena.get_mut(id).map(|n| &mut n.value) {
            d.kind = DirectiveKind::Defer;
            d.arg1 = Some(expr);
        }
        Ok(id)
    }
}

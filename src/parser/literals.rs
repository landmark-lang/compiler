use super::{ParseResult, Parser};
use crate::ast::{
    AstArena, AstKind, AstValue, DataType, DirectiveKind, FunctionId, NodeId, ValueType,
};
use crate::model::token::TokenKind;

impl Parser {
    pub fn parse_function_literal(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(
            TokenKind::Function,
            "the 'fn' keyword for a function literal",
        )?;
        let id = self.init_function_literal_node(
            arena,
            parent,
            context,
            token.span.line,
            token.span.column,
        );
        self.parse_function_literal_parameters(arena, id, context)?;
        self.parse_function_literal_return_type(arena, id, context)?;
        self.parse_function_literal_body(arena, id, context, token.span.line, token.span.column)?;

        Ok(id)
    }

    fn init_function_literal_node(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        line: u32,
        column: u32,
    ) -> NodeId {
        let id = arena.init_ast(
            AstKind::FunctionDeclaration,
            self.file.clone(),
            Some(context),
            Some(parent),
            line,
            column,
        );
        if let Some(function) = arena.get_mut(id).and_then(|node| node.as_function_mut()) {
            function.identifier = Some(FunctionId {
                tag: "fn".to_owned(),
                signature: String::new(),
                generics: None,
                is_constructor_invocation: false,
                params: Vec::new(),
            });
        }
        id
    }

    fn parse_function_literal_parameters(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
    ) -> ParseResult<()> {
        self.eat(
            TokenKind::LParen,
            "an opening parenthesis for function parameters",
        )?;

        while self.next().kind != TokenKind::RParen {
            self.parse_function_literal_parameter(arena, id, context)?;
            if self.next().kind != TokenKind::RParen {
                self.eat(TokenKind::Comma, "a comma between function parameters")?;
            }
        }

        self.eat(
            TokenKind::RParen,
            "a closing parenthesis for function parameters",
        )?;
        Ok(())
    }

    fn parse_function_literal_parameter(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
    ) -> ParseResult<()> {
        let param_token = self.eat(TokenKind::Identifier, "a function parameter name")?;
        // Only value functions may defer a parameter to the expected callback type.
        let annotated = self.next().kind == TokenKind::Colon;
        if annotated {
            self.cursor += 1;
        }

        let mut flags = crate::ast::FLAG_FINAL;
        if annotated && self.next().kind == TokenKind::Mutable {
            self.cursor += 1;
            flags |= crate::ast::FLAG_MUTABLE;
        }
        if annotated && self.next().kind == TokenKind::Reference {
            self.cursor += 1;
            flags |= crate::ast::FLAG_REFERENCE;
        }

        let data_type = annotated
            .then(|| self.parse_data_type(arena, id, context))
            .transpose()?;
        let param_id = arena.init_ast(
            AstKind::VariableDeclaration,
            self.file.clone(),
            Some(context),
            Some(id),
            param_token.span.line,
            param_token.span.column,
        );
        if let Some(param) = arena.get_mut(param_id) {
            param.id = param_token.value;
            param.flags = flags;
            param.scope = crate::ast::SCOPE_LOCAL;
            if let Some(variable) = param.as_variable_mut() {
                variable.data_type = data_type;
            }
        }
        if let Some(function) = arena.get_mut(id).and_then(|node| node.as_function_mut()) {
            function.params.push(param_id);
            if let Some(identifier) = function.identifier.as_mut() {
                identifier.params.push(param_id);
            }
        }

        Ok(())
    }

    fn parse_function_literal_return_type(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
    ) -> ParseResult<()> {
        let return_type = if self.next().kind == TokenKind::Colon {
            self.cursor += 1;
            self.parse_data_type(arena, id, context)?
        } else {
            DataType {
                type_data: None,
                typename: "fn".to_owned(),
                value_type: ValueType::Object,
                template: None,
                is_reference_type: false,
            }
        };

        if let Some(function) = arena.get_mut(id).and_then(|node| node.as_function_mut()) {
            function.return_type = Some(return_type);
        }
        Ok(())
    }

    fn parse_function_literal_body(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
        line: u32,
        column: u32,
    ) -> ParseResult<()> {
        match self.next().kind {
            TokenKind::LBrace => {
                let block = self.parse_block(arena, id, context, TokenKind::Function)?;
                let children = arena
                    .get(block)
                    .and_then(|node| node.as_block())
                    .map(|block| block.children.clone())
                    .unwrap_or_default();
                if let Some(function) = arena.get_mut(id).and_then(|node| node.as_function_mut()) {
                    function.children.children = children;
                }
            }
            TokenKind::Arrow => {
                self.cursor += 1;
                // The enclosing binding or call owns the terminator.
                let value = self.parse_expression(arena, id, context)?;
                let return_node = arena.init_ast(
                    AstKind::Directive,
                    self.file.clone(),
                    Some(context),
                    Some(id),
                    line,
                    column,
                );
                if let Some(AstValue::Directive(directive)) =
                    arena.get_mut(return_node).map(|node| &mut node.value)
                {
                    directive.kind = DirectiveKind::Return;
                    directive.arg1 = Some(value);
                }
                if let Some(function) = arena.get_mut(id).and_then(|node| node.as_function_mut()) {
                    function.children.add(return_node);
                }
            }
            TokenKind::Semicolon => self.cursor += 1,
            _ => {}
        }

        Ok(())
    }

    pub fn parse_list_literal(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::LBracket, "an opening bracket for a list literal")?;
        let id = arena.init_ast(
            AstKind::ListLiteral,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        while self.next().kind != TokenKind::RBracket {
            let element = self.parse_expression(arena, id, context)?;
            if let Some(block) = arena.get_mut(id).and_then(|node| node.as_block_mut()) {
                block.add(element);
            }
            if self.next().kind != TokenKind::RBracket {
                self.eat(TokenKind::Comma, "a comma between list literal elements")?;
            }
        }
        self.eat(TokenKind::RBracket, "a closing bracket for a list literal")?;
        Ok(id)
    }

    pub fn parse_tuple_literal(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Tuple, "the 'tuple' keyword for a tuple literal")?;
        self.eat(
            TokenKind::LParen,
            "an opening parenthesis for a tuple literal",
        )?;
        let id = arena.init_ast(
            AstKind::TupleLiteral,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        while self.next().kind != TokenKind::RParen {
            let element = self.parse_expression(arena, id, context)?;
            if let Some(block) = arena.get_mut(id).and_then(|node| node.as_block_mut()) {
                block.add(element);
            }
            if self.next().kind != TokenKind::RParen {
                self.eat(TokenKind::Comma, "a comma between tuple literal elements")?;
            }
        }
        self.eat(
            TokenKind::RParen,
            "a closing parenthesis for a tuple literal",
        )?;
        Ok(id)
    }

    pub fn parse_object_literal(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let start = self.next().clone();
        let data_type = self.parse_data_type(arena, parent, context)?;
        self.eat(TokenKind::LBrace, "an opening brace for an object literal")?;
        let id = arena.init_ast(
            AstKind::ObjectLiteral,
            self.file.clone(),
            Some(context),
            Some(parent),
            start.span.line,
            start.span.column,
        );
        if let Some(object) = arena
            .get_mut(id)
            .and_then(|node| node.as_object_literal_mut())
        {
            object.data_type = Some(data_type);
        }

        while self.next().kind != TokenKind::RBrace {
            let name = self.eat(TokenKind::Identifier, "an object literal property name")?;
            self.eat(
                TokenKind::Colon,
                "a colon after an object literal property name",
            )?;
            let value = self.parse_expression(arena, id, context)?;
            if let Some(object) = arena
                .get_mut(id)
                .and_then(|node| node.as_object_literal_mut())
            {
                object.properties.push(crate::ast::ObjectProperty {
                    name: name.value,
                    value: Some(value),
                });
            }
            if self.next().kind != TokenKind::RBrace {
                self.eat(
                    TokenKind::Comma,
                    "a comma between object literal properties",
                )?;
            }
        }
        self.eat(TokenKind::RBrace, "a closing brace for an object literal")?;
        Ok(id)
    }
}

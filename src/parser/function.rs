use super::{ParseResult, Parser};
use crate::ast::{
    AstArena, AstKind, AstValue, DataType, DirectiveKind, FunctionId, NodeId, ValueType,
};
use crate::model::token::TokenKind;

impl Parser {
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
        self.parse_function_signature_tail(arena, id, context, token.span.line, token.span.column)?;
        Ok(id)
    }

    fn parse_function_signature_tail(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
        line: u32,
        column: u32,
    ) -> ParseResult<()> {
        if self.next().kind == TokenKind::LParen {
            self.cursor += 1;
            while self.next().kind != TokenKind::RParen {
                let mut param_flags = crate::ast::FLAG_FINAL;
                if self.next().kind == TokenKind::Mutable {
                    self.cursor += 1;
                    param_flags |= crate::ast::FLAG_MUTABLE;
                }
                if self.next().kind == TokenKind::Reference {
                    self.cursor += 1;
                    param_flags |= crate::ast::FLAG_REFERENCE;
                }
                let param_token = if self.next().is_identifier() {
                    let token = self.next().clone();
                    self.cursor += 1;
                    token
                } else {
                    return Err(self.error("PARSE-FN-002", "Expected a function parameter name."));
                };
                let mut data_type = None;
                if self.next().kind == TokenKind::Colon {
                    self.cursor += 1;
                    data_type = Some(self.parse_data_type(arena, id, context)?);
                }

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
                    param.scope = crate::ast::SCOPE_LOCAL;
                    param.flags = param_flags;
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

                if self.next().kind != TokenKind::RParen {
                    self.eat(TokenKind::Comma, "a comma between function parameters")?;
                }
            }
            self.eat(
                TokenKind::RParen,
                "a closing parenthesis for function parameters",
            )?;
        }

        if self.next().kind == TokenKind::Colon {
            self.cursor += 1;
            let return_type = self.parse_data_type(arena, id, context)?;
            if let Some(function) = arena.get_mut(id).and_then(|node| node.as_function_mut()) {
                function.return_type = Some(return_type);
            }
        } else if let Some(function) = arena.get_mut(id).and_then(|node| node.as_function_mut()) {
            function.return_type = Some(DataType {
                type_data: None,
                typename: "fn".to_owned(),
                value_type: ValueType::Object,
                template: None,
                is_reference_type: false,
            });
        }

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
                let value = self.parse_statement(arena, id, context)?;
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
            TokenKind::Semicolon => {
                self.cursor += 1;
            }
            _ => {}
        }

        Ok(())
    }

    pub fn parse_function_call(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Identifier, "a function name")?;
        let id = arena.init_ast(
            AstKind::FunctionCall,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(node) = arena.get_mut(id) {
            node.id = token.value.clone();
            node.alias = token.value.clone();
            if let Some(call) = node.as_function_call_mut() {
                call.function_identifier = Some(FunctionId {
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
            if generics.is_unsatisfied() {
                return Err(self.error(
                    "PARSE-FN-001",
                    "Function call generic parameters must be satisfied.",
                ));
            }
            if let Some(call) = arena
                .get_mut(id)
                .and_then(|node| node.as_function_call_mut())
            {
                if let Some(identifier) = call.function_identifier.as_mut() {
                    identifier.generics = Some(Box::new(generics.clone()));
                }
                call.generic_template = Some(Box::new(generics));
            }
        }

        self.eat(
            TokenKind::LParen,
            "an opening parenthesis for function arguments",
        )?;
        while self.next().kind != TokenKind::RParen {
            let mut flags = 0;
            let span = self.current_span();
            if self.next().kind == TokenKind::Mutable {
                self.cursor += 1;
                flags |= crate::ast::FLAG_MUTABLE;
            }
            if self.next().kind == TokenKind::Reference {
                self.cursor += 1;
                flags |= crate::ast::FLAG_REFERENCE;
            }

            let value = self.parse_expression(arena, id, context)?;
            let arg_id = arena.init_ast(
                AstKind::FunctionArgument,
                self.file.clone(),
                Some(context),
                Some(id),
                span.line,
                span.column,
            );
            if let Some(arg) = arena.get_mut(arg_id) {
                arg.flags = flags;
                if let Some(identifier) = arg.as_identifier_mut() {
                    identifier.tagged = Some(value);
                }
            }
            if let Some(call) = arena
                .get_mut(id)
                .and_then(|node| node.as_function_call_mut())
            {
                call.arguments.push(arg_id);
                if let Some(identifier) = call.function_identifier.as_mut() {
                    identifier.params.push(arg_id);
                }
            }

            if self.next().kind != TokenKind::RParen {
                self.eat(TokenKind::Comma, "a comma between function arguments")?;
            }
        }
        self.eat(
            TokenKind::RParen,
            "a closing parenthesis for function arguments",
        )?;
        Ok(id)
    }
}

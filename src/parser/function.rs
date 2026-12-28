use super::{ParseResult, Parser};
use crate::ast::{
    AstArena, AstKind, AstValue, DataType, DirectiveKind, FunctionId, NodeId, ValueType,
};
use crate::model::token::{Token, TokenKind};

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
        self.parse_optional_function_parameters(arena, id, context)?;
        self.parse_function_return_type(arena, id, context)?;
        let start = arena.len();
        self.parse_function_tail_body(arena, id, context, line, column)?;
        if arena.get(id).unwrap().flags & crate::ast::FLAG_UNSAFE != 0 {
            self.mark_opaque(arena, start);
        }

        Ok(())
    }

    fn parse_optional_function_parameters(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
    ) -> ParseResult<()> {
        if self.next().kind != TokenKind::LParen {
            return Ok(());
        }

        self.cursor += 1;
        while self.next().kind != TokenKind::RParen {
            self.parse_function_parameter(arena, id, context)?;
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

    fn parse_function_parameter(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
    ) -> ParseResult<()> {
        let comptime = if self.next().kind == TokenKind::Comptime {
            self.cursor += 1;
            crate::ast::FLAG_COMPTIME
        } else {
            0
        };
        let mut param_flags =
            self.consume_mutability_and_reference_flags(crate::ast::FLAG_FINAL | comptime);
        let param_token = self.parse_function_parameter_name()?;
        let data_type =
            self.parse_optional_function_parameter_type(arena, id, context, &mut param_flags)?;
        let param_id = self.create_function_parameter_node(
            arena,
            id,
            context,
            param_token,
            param_flags,
            data_type,
        );
        self.attach_function_parameter(arena, id, param_id);
        Ok(())
    }

    fn consume_mutability_and_reference_flags(&mut self, mut flags: u32) -> u32 {
        if self.next().kind == TokenKind::Mutable {
            self.cursor += 1;
            flags |= crate::ast::FLAG_MUTABLE;
        }
        if self.next().kind == TokenKind::Reference {
            self.cursor += 1;
            flags |= crate::ast::FLAG_REFERENCE;
        }
        flags
    }

    fn parse_function_parameter_name(&mut self) -> ParseResult<Token> {
        if self.next().is_identifier() {
            let token = self.next().clone();
            self.cursor += 1;
            Ok(token)
        } else {
            Err(self.error("PARSE-FN-002", "Expected a function parameter name."))
        }
    }

    fn parse_optional_function_parameter_type(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
        param_flags: &mut u32,
    ) -> ParseResult<Option<DataType>> {
        if self.next().kind != TokenKind::Colon {
            return Ok(None);
        }

        self.cursor += 1;
        *param_flags = self.consume_mutability_and_reference_flags(*param_flags);
        Ok(Some(self.parse_data_type(arena, id, context)?))
    }

    fn create_function_parameter_node(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
        param_token: Token,
        param_flags: u32,
        data_type: Option<DataType>,
    ) -> NodeId {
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
        param_id
    }

    fn attach_function_parameter(&mut self, arena: &mut AstArena, id: NodeId, param_id: NodeId) {
        if let Some(function) = arena.get_mut(id).and_then(|node| node.as_function_mut()) {
            function.params.push(param_id);
            if let Some(identifier) = function.identifier.as_mut() {
                identifier.params.push(param_id);
            }
        }
    }

    fn parse_function_return_type(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
    ) -> ParseResult<()> {
        let return_type = if self.next().kind == TokenKind::Colon {
            self.cursor += 1;
            self.parse_data_type(arena, id, context)?
        } else {
            Self::default_function_return_type()
        };

        if let Some(function) = arena.get_mut(id).and_then(|node| node.as_function_mut()) {
            function.return_type = Some(return_type);
        }

        Ok(())
    }

    fn default_function_return_type() -> DataType {
        DataType {
            type_data: None,
            typename: "fn".to_owned(),
            value_type: ValueType::Object,
            template: None,
            is_reference_type: false,
        }
    }

    fn parse_function_tail_body(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
        line: u32,
        column: u32,
    ) -> ParseResult<()> {
        match self.next().kind {
            TokenKind::LBrace => self.parse_function_block_body(arena, id, context),
            TokenKind::Arrow => self.parse_function_arrow_body(arena, id, context, line, column),
            TokenKind::Semicolon => {
                arena.get_mut(id).unwrap().flags |= crate::ast::FLAG_NATIVE;
                self.cursor += 1;
                Ok(())
            }
            _ => Err(self.error("PARSE-FN-BODY", "Expected a function body or semicolon.")),
        }
    }

    fn parse_function_block_body(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
    ) -> ParseResult<()> {
        let block = self.parse_block(arena, id, context, TokenKind::Function)?;
        let children = arena
            .get(block)
            .and_then(|node| node.as_block())
            .map(|block| block.children.clone())
            .unwrap_or_default();
        if let Some(function) = arena.get_mut(id).and_then(|node| node.as_function_mut()) {
            function.children.children = children;
        }
        Ok(())
    }

    fn parse_function_arrow_body(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
        line: u32,
        column: u32,
    ) -> ParseResult<()> {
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
        Ok(())
    }

    pub fn parse_function_call(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Identifier, "a function name")?;
        let id = self.create_function_call_node(arena, parent, context, token);
        self.parse_function_call_generics(arena, id, context)?;
        self.parse_function_call_arguments(arena, id, context)?;
        Ok(id)
    }

    pub fn parse_function_call_from_callee(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        callee: NodeId,
    ) -> ParseResult<NodeId> {
        let id = self.create_function_call_node_from_callee(arena, parent, context, callee);
        self.parse_function_call_generics(arena, id, context)?;
        self.parse_function_call_arguments(arena, id, context)?;
        Ok(id)
    }

    fn create_function_call_node(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        token: Token,
    ) -> NodeId {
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
        id
    }

    fn create_function_call_node_from_callee(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        callee: NodeId,
    ) -> NodeId {
        let (tag, alias, line, column) = arena
            .get(callee)
            .map(|node| (node.id.clone(), node.alias.clone(), node.line, node.column))
            .unwrap_or_default();
        let id = arena.init_ast(
            AstKind::FunctionCall,
            self.file.clone(),
            Some(context),
            Some(parent),
            line,
            column,
        );
        if let Some(node) = arena.get_mut(id) {
            node.id = tag.clone();
            node.alias = if alias.is_empty() { tag.clone() } else { alias };
            if let Some(call) = node.as_function_call_mut() {
                call.tagged = Some(callee);
                call.function_identifier = Some(FunctionId {
                    tag,
                    signature: String::new(),
                    generics: None,
                    is_constructor_invocation: false,
                    params: Vec::new(),
                });
            }
        }
        id
    }

    fn parse_function_call_generics(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
    ) -> ParseResult<()> {
        if self.next().kind != TokenKind::LBracket {
            return Ok(());
        }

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

        Ok(())
    }

    fn parse_function_call_arguments(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
    ) -> ParseResult<()> {
        self.eat(
            TokenKind::LParen,
            "an opening parenthesis for function arguments",
        )?;

        while self.next().kind != TokenKind::RParen {
            self.parse_function_call_argument(arena, id, context)?;
            if self.next().kind != TokenKind::RParen {
                self.eat(TokenKind::Comma, "a comma between function arguments")?;
            }
        }

        self.eat(
            TokenKind::RParen,
            "a closing parenthesis for function arguments",
        )?;
        Ok(())
    }

    fn parse_function_call_argument(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        context: NodeId,
    ) -> ParseResult<()> {
        let span = self.current_span();
        let flags = if self.next().kind == TokenKind::Mutable {
            self.cursor += 1;
            crate::ast::FLAG_MUTABLE
        } else {
            0
        };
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
        Ok(())
    }
}

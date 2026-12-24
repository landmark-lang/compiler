use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, DataType, NodeId, ValueType};
use crate::model::token::{Token, TokenKind};

#[derive(Debug, Clone, Default)]
pub struct ResolvedContext {
    pub ast: Option<NodeId>,
    pub functions: Vec<NodeId>,
    pub types: Vec<NodeId>,
    pub namespaces: Vec<NodeId>,
    pub values: Vec<NodeId>,
}

impl ResolvedContext {
    pub fn add_function(&mut self, node: NodeId) {
        self.functions.push(node);
    }
    pub fn add_type(&mut self, node: NodeId) {
        self.types.push(node);
    }
    pub fn add_namespace(&mut self, node: NodeId) {
        self.namespaces.push(node);
    }
    pub fn add_value(&mut self, node: NodeId) {
        self.values.push(node);
    }
}

impl Parser {
    pub fn parse_data_type(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<DataType> {
        let token = self.next().clone();
        match token.kind {
            TokenKind::Function => self.parse_function_data_type(arena, parent, context, token),
            TokenKind::Tuple => self.parse_tuple_data_type(arena, parent, context, token),
            TokenKind::Self_ | TokenKind::Identifier => {
                self.parse_named_data_type(arena, parent, context, token)
            }
            _ => Err(self.error(
                "PARSE-TYPE-001",
                format!("Unexpected token '{}' while parsing a type.", token.value),
            )),
        }
    }

    fn parse_function_data_type(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        token: Token,
    ) -> ParseResult<DataType> {
        self.cursor += 1;
        let type_data = if self.next().kind == TokenKind::LParen {
            Some(self.parse_functional_type(
                arena,
                parent,
                context,
                token.span.line,
                token.span.column,
            )?)
        } else {
            None
        };
        Ok(DataType {
            type_data,
            typename: "fn".to_owned(),
            value_type: ValueType::Functional,
            template: None,
            is_reference_type: false,
        })
    }

    fn parse_tuple_data_type(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        token: Token,
    ) -> ParseResult<DataType> {
        self.cursor += 1;
        let type_data = if self.next().kind == TokenKind::LParen {
            Some(self.parse_tuple_type(
                arena,
                parent,
                context,
                token.span.line,
                token.span.column,
            )?)
        } else {
            None
        };
        Ok(DataType {
            type_data,
            typename: "tuple".to_owned(),
            value_type: ValueType::Tuple,
            template: None,
            is_reference_type: false,
        })
    }

    fn parse_named_data_type(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        token: Token,
    ) -> ParseResult<DataType> {
        let type_id = self.parse_type_identifier(arena, parent, context)?;
        let name = arena
            .get(type_id)
            .map(|node| node.id.clone())
            .unwrap_or_else(|| token.value.clone());

        // In a declared type, an alias qualifies a type in another module.
        // Value expressions still parse static access in the Pratt parser.
        let name = if self.next().kind == TokenKind::StaticReference {
            self.cursor += 1;
            let member = self.eat(TokenKind::Identifier, "a module type name")?;
            format!("{}::{}", name, member.value)
        } else {
            name
        };
        let mut data_type = DataType {
            type_data: Some(type_id),
            typename: name.clone(),
            value_type: ValueType::Object,
            template: None,
            is_reference_type: false,
        };

        self.attach_optional_type_template(arena, parent, context, &name, &mut data_type)?;
        Ok(data_type)
    }

    fn attach_optional_type_template(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        name: &str,
        data_type: &mut DataType,
    ) -> ParseResult<()> {
        if self.next().kind != TokenKind::LBracket {
            return Ok(());
        }

        let template = self.parse_generic_template(arena, parent, context)?;
        data_type.typename = format!("{}{}", name, template.display_value());
        data_type.template = Some(Box::new(template));
        Ok(())
    }

    /// Parse a `fn(type1, type2, ...) [=> return_type]` functional type.
    /// Called after consuming the `fn` keyword.
    fn parse_functional_type(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        line: u32,
        column: u32,
    ) -> ParseResult<NodeId> {
        let id = arena.init_ast(
            AstKind::FunctionalType,
            self.file.clone(),
            Some(context),
            Some(parent),
            line,
            column,
        );
        self.eat(
            TokenKind::LParen,
            "an opening parenthesis for a functional type",
        )?;
        while self.next().kind != TokenKind::RParen && self.next().kind != TokenKind::Eof {
            let param_type = self.parse_data_type(arena, id, context)?;
            // Allocate a TypeIdentifier node to represent the parameter type.
            let param_id = arena.init_ast(
                AstKind::TypeIdentifier,
                self.file.clone(),
                Some(context),
                Some(id),
                line,
                column,
            );
            if let Some(node) = arena.get_mut(param_id) {
                node.type_operand = Some(param_type.clone());
                node.id = param_type.typename.clone();
                node.alias = param_type.typename.clone();
            }
            if let Some(ft) = arena.get_mut(id).and_then(|n| n.as_functional_type_mut()) {
                ft.params.push(param_id);
            }
            if self.next().kind != TokenKind::RParen {
                self.eat(
                    TokenKind::Comma,
                    "a comma between functional type parameters",
                )?;
            }
        }
        self.eat(
            TokenKind::RParen,
            "a closing parenthesis for a functional type",
        )?;
        if self.next().kind == TokenKind::Arrow {
            self.cursor += 1;
            let return_type = self.parse_data_type(arena, id, context)?;
            if let Some(ft) = arena.get_mut(id).and_then(|n| n.as_functional_type_mut()) {
                ft.return_type = Some(return_type);
            }
        }
        Ok(id)
    }

    /// Parse a `tuple(type1, type2, ...)` tuple type.
    /// Called after consuming the `tuple` keyword.
    fn parse_tuple_type(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        line: u32,
        column: u32,
    ) -> ParseResult<NodeId> {
        let id = arena.init_ast(
            AstKind::TupleType,
            self.file.clone(),
            Some(context),
            Some(parent),
            line,
            column,
        );
        self.eat(TokenKind::LParen, "an opening parenthesis for a tuple type")?;
        while self.next().kind != TokenKind::RParen && self.next().kind != TokenKind::Eof {
            let elem_type = self.parse_data_type(arena, id, context)?;
            // Allocate a TypeIdentifier node to represent the element type.
            let elem_id = arena.init_ast(
                AstKind::TypeIdentifier,
                self.file.clone(),
                Some(context),
                Some(id),
                line,
                column,
            );
            if let Some(node) = arena.get_mut(elem_id) {
                node.type_operand = Some(elem_type.clone());
                node.id = elem_type.typename.clone();
                node.alias = elem_type.typename.clone();
            }
            if let Some(block) = arena.get_mut(id).and_then(|n| n.as_block_mut()) {
                block.add(elem_id);
            }
            if self.next().kind != TokenKind::RParen {
                self.eat(TokenKind::Comma, "a comma between tuple type elements")?;
            }
        }
        self.eat(TokenKind::RParen, "a closing parenthesis for a tuple type")?;
        Ok(id)
    }

    pub fn parse_type_identifier(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = match self.next().kind {
            TokenKind::Self_ => self.eat(TokenKind::Self_, "the 'Self' type keyword")?,
            TokenKind::Identifier => {
                self.eat(TokenKind::Identifier, "an identifier that denotes a type")?
            }
            _ => return Err(self.error("PARSE-TYPE-002", "Expected a type identifier.")),
        };
        let id = arena.init_ast(
            AstKind::TypeIdentifier,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(node) = arena.get_mut(id) {
            node.id = token.value.clone();
            node.alias = token.value;
        }
        Ok(id)
    }
}

use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, DataType, NodeId, ValueType};
use crate::model::token::TokenKind;

#[derive(Debug, Clone, Default)]
pub struct ResolvedContext {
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
            TokenKind::Function => {
                self.cursor += 1;
                Ok(DataType {
                    type_data: None,
                    typename: "fn".to_owned(),
                    value_type: ValueType::Functional,
                    template: None,
                    is_reference_type: false,
                })
            }
            TokenKind::Tuple => {
                self.cursor += 1;
                Ok(DataType {
                    type_data: None,
                    typename: "tuple".to_owned(),
                    value_type: ValueType::Tuple,
                    template: None,
                    is_reference_type: false,
                })
            }
            TokenKind::Self_ | TokenKind::Identifier => {
                let type_id = self.parse_type_identifier(arena, parent, context)?;
                let name = arena
                    .get(type_id)
                    .map(|node| node.id.clone())
                    .unwrap_or_else(|| token.value.clone());
                let mut data_type = DataType {
                    type_data: Some(type_id),
                    typename: name.clone(),
                    value_type: ValueType::Object,
                    template: None,
                    is_reference_type: false,
                };

                if self.next().kind == TokenKind::LBracket {
                    let template = self.parse_generic_template(arena, parent, context)?;
                    data_type.typename = format!("{}{}", name, template.display_value());
                    data_type.template = Some(Box::new(template));
                }

                Ok(data_type)
            }
            _ => Err(self.error(
                "PARSE-TYPE-001",
                format!("Unexpected token '{}' while parsing a type.", token.value),
            )),
        }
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

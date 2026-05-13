use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, AstValue, DataType, GenericTemplate, NodeId, ValueType};
use crate::model::token::TokenKind;

impl GenericTemplate {
    pub fn display_value(&self) -> String {
        if !self.value.is_empty() {
            return self.value.clone();
        }

        if self.list.is_empty() {
            return String::new();
        }

        let entries = self
            .list
            .iter()
            .map(|entry| entry.typename.as_str())
            .collect::<Vec<_>>()
            .join(", ");
        format!("[{entries}]")
    }

    pub fn is_satisfied(&self) -> bool {
        self.unsatisfied_entries == 0
    }

    pub fn is_unsatisfied(&self) -> bool {
        self.unsatisfied_entries > 0
    }

    pub fn is_declaration(&self) -> bool {
        self.is_declaration
    }

    pub fn is_partially_satisfied(&self) -> bool {
        self.unsatisfied_entries > 0 && self.unsatisfied_entries < self.list.len() as u32
    }
}

impl Parser {
    /// Parse a generic template, mirroring Go's `parseGenerics`.
    ///
    /// Declaration entries use `type T`, unsatisfied use `?`, and concrete
    /// type arguments use the regular type parser. Generic declaration nodes
    /// are still arena-backed so constraints can be resolved later.
    pub fn parse_generic_template(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<GenericTemplate> {
        self.eat(
            TokenKind::LBracket,
            "the '[' token to start a generic template",
        )?;

        let mut template = GenericTemplate {
            list: Vec::new(),
            unsatisfied_entries: 0,
            is_declaration: false,
            value: String::new(),
        };
        let mut raw_entries = Vec::new();

        while self.next().kind != TokenKind::RBracket {
            if self.next().kind == TokenKind::Eof {
                return Err(self.error(
                    "PARSE-GENERIC-001",
                    "Unexpected end of file while parsing a generic template.",
                ));
            }

            let data_type = match self.next().kind {
                TokenKind::TypeDeclaration => {
                    let type_data = self.parse_generic_type_declaration(arena, parent, context)?;
                    template.unsatisfied_entries += 1;
                    template.is_declaration = true;
                    type_data
                }
                TokenKind::GenericWildcard => {
                    self.eat(TokenKind::GenericWildcard, "the '?' generic wildcard")?;
                    template.unsatisfied_entries += 1;
                    DataType {
                        type_data: None,
                        typename: "?".to_owned(),
                        value_type: ValueType::Generic,
                        template: None,
                        is_reference_type: false,
                    }
                }
                _ => self.parse_data_type(arena, parent, context)?,
            };

            raw_entries.push(data_type.typename.clone());
            template.list.push(data_type);

            if self.next().kind == TokenKind::RBracket {
                break;
            }

            self.eat(
                TokenKind::Comma,
                "a comma ',' between generic template entries",
            )?;
        }

        let end = self.eat(
            TokenKind::RBracket,
            "the ']' token to close a generic template",
        )?;
        if template.list.is_empty() {
            return Err(self.error_at(
                "PARSE-GENERIC-002",
                "A generic template must have at least one parameter.",
                end.span,
            ));
        }

        template.value = format!("[{}]", raw_entries.join(", "));
        Ok(template)
    }

    /// Stable parity surface for type argument parsing in stable parser.
    pub fn parse_type_argument_list(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<Vec<DataType>> {
        Ok(self.parse_generic_template(arena, parent, context)?.list)
    }

    fn parse_generic_type_declaration(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<DataType> {
        self.eat(
            TokenKind::TypeDeclaration,
            "the 'type' keyword in a generic declaration",
        )?;
        let token = self.eat(TokenKind::Identifier, "a generic type identifier")?;

        let id = arena.init_ast(
            AstKind::GenericType,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );

        let parent_alias = arena
            .get(parent)
            .map(|node| node.alias.clone())
            .unwrap_or_default();
        let alias = format!("{parent_alias}_$${}", token.value);

        if let Some(node) = arena.get_mut(id) {
            node.id = token.value.clone();
            node.alias = alias.clone();
        }

        if matches!(
            self.next().kind,
            TokenKind::LogicalNot | TokenKind::LogicalEquals
        ) {
            let disallow = self.next().kind == TokenKind::LogicalNot;
            self.cursor += 1;
            let constraint = self.parse_type_identifier(arena, parent, context)?;

            if let Some(node) = arena.get_mut(id) {
                if let AstValue::GenericType(ref mut generic) = node.value {
                    generic.disallow = disallow;
                    generic.filters.push(constraint);
                }
            }
        }

        Ok(DataType {
            type_data: Some(id),
            typename: alias,
            value_type: ValueType::Generic,
            template: None,
            is_reference_type: false,
        })
    }
}

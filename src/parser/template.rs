use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, AstValue, DataType, GenericTemplate, NodeId, ValueType};
use crate::model::token::{Token, TokenKind};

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

        let mut template = Self::new_generic_template();
        let mut raw_entries = Vec::new();

        self.parse_generic_template_entries(
            arena,
            parent,
            context,
            &mut template,
            &mut raw_entries,
        )?;
        self.finalize_generic_template(template, raw_entries)
    }

    fn new_generic_template() -> GenericTemplate {
        GenericTemplate {
            list: Vec::new(),
            unsatisfied_entries: 0,
            is_declaration: false,
            value: String::new(),
        }
    }

    fn parse_generic_template_entries(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        template: &mut GenericTemplate,
        raw_entries: &mut Vec<String>,
    ) -> ParseResult<()> {
        while self.next().kind != TokenKind::RBracket {
            self.ensure_generic_template_not_eof()?;
            let data_type = self.parse_generic_template_entry(arena, parent, context, template)?;
            raw_entries.push(data_type.typename.clone());
            template.list.push(data_type);

            if self.next().kind != TokenKind::RBracket {
                self.eat(
                    TokenKind::Comma,
                    "a comma ',' between generic template entries",
                )?;
            }
        }

        Ok(())
    }

    fn ensure_generic_template_not_eof(&mut self) -> ParseResult<()> {
        if self.next().kind == TokenKind::Eof {
            return Err(self.error(
                "PARSE-GENERIC-001",
                "Unexpected end of file while parsing a generic template.",
            ));
        }
        Ok(())
    }

    fn parse_generic_template_entry(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        template: &mut GenericTemplate,
    ) -> ParseResult<DataType> {
        match self.next().kind {
            TokenKind::TypeDeclaration => {
                let type_data = self.parse_generic_type_declaration(arena, parent, context)?;
                template.unsatisfied_entries += 1;
                template.is_declaration = true;
                Ok(type_data)
            }
            TokenKind::GenericWildcard => {
                self.eat(TokenKind::GenericWildcard, "the '?' generic wildcard")?;
                template.unsatisfied_entries += 1;
                Ok(DataType {
                    type_data: None,
                    typename: "?".to_owned(),
                    value_type: ValueType::Generic,
                    template: None,
                    is_reference_type: false,
                })
            }
            _ => self.parse_data_type(arena, parent, context),
        }
    }

    fn finalize_generic_template(
        &mut self,
        mut template: GenericTemplate,
        raw_entries: Vec<String>,
    ) -> ParseResult<GenericTemplate> {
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
        let (id, alias) = self.init_generic_type_node(arena, parent, context, &token);
        self.parse_generic_type_constraint(arena, parent, context, id)?;

        Ok(self.build_generic_data_type(id, alias))
    }

    fn init_generic_type_node(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        token: &Token,
    ) -> (NodeId, String) {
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

        (id, alias)
    }

    fn parse_generic_type_constraint(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        id: NodeId,
    ) -> ParseResult<()> {
        if !matches!(
            self.next().kind,
            TokenKind::LogicalNot | TokenKind::LogicalEquals
        ) {
            return Ok(());
        }

        let disallow = self.next().kind == TokenKind::LogicalNot;
        self.cursor += 1;
        let constraint_type = self.parse_data_type(arena, parent, context)?;
        let constraint =
            self.create_constraint_type_identifier(arena, parent, context, &constraint_type);

        if let Some(node) = arena.get_mut(id) {
            if let AstValue::GenericType(ref mut generic) = node.value {
                generic.disallow = disallow;
                generic.filters.push(constraint);
            }
        }

        Ok(())
    }

    fn build_generic_data_type(&self, id: NodeId, alias: String) -> DataType {
        DataType {
            type_data: Some(id),
            typename: alias,
            value_type: ValueType::Generic,
            template: None,
            is_reference_type: false,
        }
    }

    fn create_constraint_type_identifier(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        data_type: &DataType,
    ) -> NodeId {
        let id = arena.init_ast(
            AstKind::TypeIdentifier,
            self.file.clone(),
            Some(context),
            Some(parent),
            self.current_span().line,
            self.current_span().column,
        );

        if let Some(node) = arena.get_mut(id) {
            node.id = data_type.typename.clone();
            node.alias = data_type.typename.clone();
            // Preserve the full constraint. Reconstructing it from its displayed
            // name loses callback parameters and nested tuple structure.
            node.type_operand = Some(data_type.clone());
        }

        id
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::config::PackageManifest;

    fn parser_for(source: &str) -> Parser {
        let mut parser = Parser::new("/tmp", PackageManifest::default());
        parser.file = "template.lmk".to_owned();
        parser.tokens = crate::lexer::Lexer::new(source, "template.lmk").tokenize();
        parser
    }

    #[test]
    fn parses_generic_constraint_with_templated_type() {
        let mut parser = parser_for("[type TIter == Iterable[T]]");
        let mut arena = AstArena::new();
        let root = arena.init_ast(AstKind::ClassDeclaration, "template.lmk", None, None, 1, 1);

        let template = parser
            .parse_generic_template(&mut arena, root, root)
            .expect("generic template parses");

        let generic_id = template.list[0].type_data.expect("generic type node");
        let generic = arena
            .get(generic_id)
            .and_then(|node| node.as_generic_type())
            .expect("generic payload");
        let constraint = arena
            .get(generic.filters[0])
            .expect("constraint node exists");

        assert_eq!(constraint.id, "Iterable[T]");
        assert_eq!(constraint.alias, "Iterable[T]");
    }
}

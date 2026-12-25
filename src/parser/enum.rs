use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, AstValue, DataType, NodeId, ValueType};
use crate::model::token::{Token, TokenKind};

impl Parser {
    /// Stable parity surface for `parseEnumDeclaration`.
    pub fn parse_enum_declaration(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        ast_flags: u32,
        ast_scope: u32,
    ) -> ParseResult<NodeId> {
        self.eat(TokenKind::Enum, "the 'enum' keyword")?;
        let name = self.eat(TokenKind::Identifier, "an enum identifier")?;
        let id = arena.init_ast(
            AstKind::EnumDeclaration,
            self.file.clone(),
            Some(context),
            Some(context),
            name.span.line,
            name.span.column,
        );
        if let Some(node) = arena.get_mut(id) {
            node.id = name.value;
            node.flags = ast_flags;
            node.scope = ast_scope;
        }
        if self.next().kind == TokenKind::LBracket {
            let generics = self.parse_generic_template(arena, id, context)?;
            if let Some(node) = arena.get_mut(id) {
                if let AstValue::Enum(ref mut enum_data) = node.value {
                    enum_data.generic_template = Some(Box::new(generics));
                }
            }
        }
        let block = self.parse_block(arena, id, context, TokenKind::Enum)?;
        let children = arena
            .get(block)
            .and_then(|node| node.as_block())
            .map(|block| block.children.clone())
            .unwrap_or_default();
        let variants = children
            .iter()
            .filter(|&&i| arena.get(i).unwrap().kind == AstKind::EnumVariant)
            .count();
        if variants == 0 {
            return Err(self.error("PARSE-ENUM-001", "An enum must have at least one variant."));
        }
        if let Some(enum_data) = arena.get_mut(id).and_then(|node| node.as_enum_mut()) {
            enum_data.variants = variants as u32;
            enum_data.children.children = children;
        }
        Ok(id)
    }

    /// Stable parity surface for `parseEnumVariant`.
    pub fn parse_enum_variant(
        &mut self,
        arena: &mut AstArena,
        parent_enum: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Identifier, "an enum variant identifier")?;
        let id = self.init_enum_variant_node(arena, parent_enum, &token);
        self.attach_enum_variant_metadata(arena, id, parent_enum, &token);
        self.parse_enum_variant_parameters(arena, id, parent_enum)?;
        Ok(id)
    }

    fn init_enum_variant_node(
        &mut self,
        arena: &mut AstArena,
        parent_enum: NodeId,
        token: &Token,
    ) -> NodeId {
        arena.init_ast(
            AstKind::EnumVariant,
            self.file.clone(),
            arena.get(parent_enum).and_then(|n| n.context),
            Some(parent_enum),
            token.span.line,
            token.span.column,
        )
    }

    fn attach_enum_variant_metadata(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        parent_enum: NodeId,
        token: &Token,
    ) {
        let enum_name = arena
            .get(parent_enum)
            .map(|node| (node.id.clone(), node.alias.clone()))
            .unwrap_or_default();

        if let Some(node) = arena.get_mut(id) {
            node.id = token.value.clone();
            if let Some(variant) = node.as_enum_variant_mut() {
                variant.data_type = Some(DataType {
                    type_data: Some(parent_enum),
                    typename: enum_name.1,
                    value_type: ValueType::Object,
                    template: None,
                    is_reference_type: false,
                });
            }
            if node.alias.is_empty() {
                node.alias = format!("{}::{}", enum_name.0, node.id);
            }
        }
    }

    fn parse_enum_variant_parameters(
        &mut self,
        arena: &mut AstArena,
        id: NodeId,
        parent_enum: NodeId,
    ) -> ParseResult<()> {
        if self.next().kind != TokenKind::LParen {
            return Ok(());
        }

        self.cursor += 1;
        while self.next().kind != TokenKind::RParen {
            let data_type = self.parse_data_type(
                arena,
                parent_enum,
                arena
                    .get(parent_enum)
                    .and_then(|n| n.context)
                    .unwrap_or(parent_enum),
            )?;
            if let Some(variant) = arena
                .get_mut(id)
                .and_then(|node| node.as_enum_variant_mut())
            {
                variant.parameters.push(data_type);
            }
            if self.next().kind != TokenKind::RParen {
                self.eat(TokenKind::Comma, "a comma between enum variant parameters")?;
            }
        }
        self.eat(
            TokenKind::RParen,
            "a closing parenthesis for enum variant parameters",
        )?;
        Ok(())
    }

    pub fn parse_enum_body(
        &mut self,
        arena: &mut AstArena,
        enum_id: NodeId,
        context: NodeId,
        inherited_scope: u32,
    ) -> ParseResult<NodeId> {
        // Variants and methods share the same annotation and visibility
        // grammar as class members. Preserve it for access and reflection.
        let attributes = self.attributes()?;
        let (flags, access) = self.eat_modifiers(Some(AstKind::EnumDeclaration))?;
        let scope = inherited_scope | access;
        let token = self.next().clone();
        let ast = match token.kind {
            TokenKind::Identifier => {
                if flags != 0 {
                    return Err(self.error("PARSE-ENUM-003", "Unexpected flag on an enum variant."));
                }
                let id = self.parse_enum_variant(arena, enum_id)?;
                if self.next().kind != TokenKind::RBrace {
                    self.eat(TokenKind::Comma, "a comma between enum variants")?;
                }
                id
            }
            TokenKind::Function => {
                self.parse_function_declaration(arena, context, enum_id, flags, scope)?
            }
            _ => {
                return Err(self.error(
                    "PARSE-ENUM-002",
                    format!("Unexpected token '{}' in enum body.", token.value),
                ))
            }
        };
        let node = arena.get_mut(ast).unwrap();
        node.attributes = attributes;
        node.scope |= scope;
        Ok(ast)
    }
}

use super::binding_power::BindingPower;
use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, AstOp, AstValue, LmkBlock, NodeId};
use crate::model::token::{Token, TokenKind};

impl Parser {
    fn parse_simple_literal(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.next().clone();
        let kind = match token.kind {
            TokenKind::LiteralInt => AstKind::IntLiteral,
            TokenKind::LiteralFloat => AstKind::FloatLiteral,
            TokenKind::LiteralString => AstKind::StringLiteral,
            TokenKind::LiteralCharacter => AstKind::CharacterLiteral,
            TokenKind::LiteralBoolean => AstKind::BooleanLiteral,
            TokenKind::LiteralNull => AstKind::NullLiteral,
            TokenKind::LiteralContext => AstKind::ContextLiteral,
            _ => {
                return Err(self.error(
                    "PARSE-EXPR-001",
                    format!("Expected a literal value, got '{}'.", token.value),
                ))
            }
        };
        self.cursor += 1;

        let id = arena.init_ast(
            kind,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(node) = arena.get_mut(id) {
            node.value = AstValue::Literal(token.value);
        }
        Ok(id)
    }

    fn parse_identifier_atom(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.next().clone();
        if !token.is_identifier() {
            return Err(self.error(
                "PARSE-EXPR-002",
                format!("Expected an identifier, got '{}'.", token.value),
            ));
        }
        self.cursor += 1;

        let id = arena.init_ast(
            AstKind::Identifier,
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

    fn parse_match_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::Match, "the 'match' keyword")?;
        let id = arena.init_ast(
            AstKind::MatchBlock,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        let conditional = self.parse_expression(arena, id, context)?;
        self.eat(TokenKind::LBrace, "a left curly brace '{' to start a match body")?;

        while self.next().kind != TokenKind::RBrace {
            let pattern = self.parse_expression(arena, id, context)?;
            self.eat(TokenKind::Arrow, "the '=>' token in a match arm")?;
            let body = self.parse_match_arm_body(arena, id, context)?;

            if let Some(match_body) = arena.get_mut(id).and_then(|node| node.as_match_body_mut()) {
                match_body.is_expression = true;
                match_body.conditional = Some(conditional);
                match_body.entries.push((pattern, body));
            }

            if self.next().kind != TokenKind::RBrace {
                self.eat(TokenKind::Comma, "a comma between match arms")?;
            }
        }

        self.eat(TokenKind::RBrace, "a right curly brace '}' to end a match body")?;
        Ok(id)
    }

    fn parse_match_arm_body(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<LmkBlock> {
        if self.next().kind == TokenKind::LBrace {
            let block_id = self.parse_block(arena, parent, context, TokenKind::Match)?;
            return Ok(arena
                .get(block_id)
                .and_then(|node| node.as_block())
                .cloned()
                .unwrap_or_default());
        }

        let value = self.parse_expression(arena, parent, context)?;
        let mut block = LmkBlock::new();
        block.add(value);
        Ok(block)
    }

    pub(crate) fn unary_op_for(token: &Token) -> Option<AstOp> {
        match token.kind {
            TokenKind::Minus => Some(AstOp::UnaryNegate),
            TokenKind::TypeOf => Some(AstOp::TypeOf),
            TokenKind::Not => Some(AstOp::Not),
            TokenKind::Reference => Some(AstOp::ObjectReference),
            TokenKind::Typename => Some(AstOp::Typename),
            TokenKind::SizeOf => Some(AstOp::SizeOf),
            _ => None,
        }
    }

    pub(crate) fn binary_op_for(token: &Token) -> Option<AstOp> {
        match token.kind {
            TokenKind::LogicalAnd => Some(AstOp::ConditionalAnd),
            TokenKind::LogicalOr => Some(AstOp::ConditionalOr),
            TokenKind::Lesser => Some(AstOp::Lesser),
            TokenKind::LesserOrEqual => Some(AstOp::LesserOrEqual),
            TokenKind::Greater => Some(AstOp::Greater),
            TokenKind::GreaterOrEqual => Some(AstOp::GreaterOrEqual),
            TokenKind::LogicalEquals => Some(AstOp::Equals),
            TokenKind::LogicalNot => Some(AstOp::NotEquals),
            TokenKind::Plus => Some(AstOp::Addition),
            TokenKind::Minus => Some(AstOp::Subtract),
            TokenKind::Multiply => Some(AstOp::Multiply),
            TokenKind::Divide => Some(AstOp::Divide),
            TokenKind::DivideFloor => Some(AstOp::DivideFloor),
            TokenKind::Modulus => Some(AstOp::Modulo),
            TokenKind::BitwiseAnd => Some(AstOp::And),
            TokenKind::BitwiseOr => Some(AstOp::Or),
            TokenKind::BitwiseLShift => Some(AstOp::LeftShift),
            TokenKind::BitwiseRShift => Some(AstOp::RightShift),
            TokenKind::BitwiseXor => Some(AstOp::Xor),
            TokenKind::As => Some(AstOp::Typecast),
            TokenKind::InstanceOf => Some(AstOp::InstanceOf),
            _ => None,
        }
    }

    pub(crate) fn assignment_op_for(token: &Token) -> Option<AstOp> {
        match token.kind {
            TokenKind::AssignEqual => Some(AstOp::InlineAssign),
            TokenKind::AssignDivide => Some(AstOp::AssignDivide),
            TokenKind::AssignLabel => Some(AstOp::AssignConstruct),
            TokenKind::AssignMinus => Some(AstOp::AssignSubtract),
            TokenKind::AssignModulus => Some(AstOp::AssignRemainder),
            TokenKind::AssignMultiply => Some(AstOp::AssignMultiply),
            TokenKind::AssignPlus => Some(AstOp::AssignAdd),
            _ => None,
        }
    }

    pub fn parse_expression_unit(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.next().clone();

        if token.kind == TokenKind::LParen {
            self.eat(
                TokenKind::LParen,
                "the opening parenthesis of a grouping expression",
            )?;
            let ast = self.parse_expression(arena, parent, context)?;
            self.eat(
                TokenKind::RParen,
                "the closing parenthesis of a grouping expression",
            )?;
            return Ok(ast);
        }

        if token.is_literal() {
            return self.parse_simple_literal(arena, parent, context);
        }

        match token.kind {
            TokenKind::LBracket => self.parse_list_literal(arena, parent, context),
            TokenKind::Function => self.parse_function_literal(arena, parent, context),
            TokenKind::Match => self.parse_match_expression(arena, parent, context),
            TokenKind::Tuple => {
                if self.peek(1).kind == TokenKind::LParen {
                    self.parse_tuple_literal(arena, parent, context)
                } else {
                    self.parse_identifier_atom(arena, parent, context)
                }
            }
            _ if Self::unary_op_for(&token).is_some() => {
                self.parse_unary_expression(arena, parent, context)
            }
            _ => self.parse_identifier_expression(arena, parent, context),
        }
    }

    pub fn parse_expression_with(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        bp: BindingPower,
    ) -> ParseResult<NodeId> {
        let mut left = self.parse_expression_unit(arena, parent, context)?;

        while self.binding_power_for(self.next().kind) > bp {
            let token = self.next().clone();
            if Self::assignment_op_for(&token).is_some() {
                left = self.parse_assignment_expression(arena, parent, context, left)?;
            } else if token.kind == TokenKind::DotClass {
                left = self.parse_object_property_reference(arena, parent, context, left)?;
            } else if token.kind == TokenKind::LBracket {
                left = self.parse_subscript_expression(arena, parent, context, left)?;
            } else if Self::binary_op_for(&token).is_some() {
                left = self.parse_binary_expression(arena, parent, context, left)?;
            } else {
                break;
            }
        }

        Ok(left)
    }

    fn parse_subscript_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        lhs: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.eat(TokenKind::LBracket, "an opening bracket for subscript access")?;
        let index = self.parse_expression(arena, parent, context)?;
        self.eat(TokenKind::RBracket, "a closing bracket for subscript access")?;
        let id = arena.init_ast(
            AstKind::Expression,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(expr) = arena.get_mut(id).and_then(|node| node.as_expression_mut()) {
            expr.left = Some(lhs);
            expr.right = Some(index);
            expr.operator = Some(AstOp::SubscriptGet);
        }
        Ok(id)
    }

    pub fn parse_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        self.parse_expression_with(arena, parent, context, BindingPower::Default)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::ast::AstOp;
    use crate::config::PackageManifest;

    fn parser_for(source: &str) -> Parser {
        let mut parser = Parser::new("/tmp", PackageManifest::default());
        parser.file = "expr.lmk".to_owned();
        parser.tokens = crate::lexer::Lexer::new(source, "expr.lmk").tokenize();
        parser
    }

    #[test]
    fn parses_binary_expression_with_precedence() {
        let mut parser = parser_for("1 + 2 * 3;");
        let mut arena = AstArena::new();
        let root = arena.init_ast(AstKind::Namespace, "expr.lmk", None, None, 1, 1);

        let ast = parser
            .parse_expression(&mut arena, root, root)
            .expect("expression parses");
        let expr = arena
            .get(ast)
            .and_then(|node| node.as_expression())
            .expect("top expression");
        assert_eq!(expr.operator, Some(AstOp::Addition));

        let rhs = expr.right.expect("right side");
        let rhs_expr = arena
            .get(rhs)
            .and_then(|node| node.as_expression())
            .expect("right side expression");
        assert_eq!(rhs_expr.operator, Some(AstOp::Multiply));
    }

    #[test]
    fn parses_unary_expression() {
        let mut parser = parser_for("-value;");
        let mut arena = AstArena::new();
        let root = arena.init_ast(AstKind::Namespace, "expr.lmk", None, None, 1, 1);

        let ast = parser
            .parse_expression(&mut arena, root, root)
            .expect("expression parses");
        let expr = arena
            .get(ast)
            .and_then(|node| node.as_expression())
            .expect("unary expression");
        assert_eq!(expr.operator, Some(AstOp::UnaryNegate));
    }

    #[test]
    fn parses_match_expression() {
        let mut parser = parser_for(
            "match this { Some(value) => value, None => panic(\"boom\"), };",
        );
        let mut arena = AstArena::new();
        let root = arena.init_ast(AstKind::Namespace, "expr.lmk", None, None, 1, 1);

        let ast = parser
            .parse_expression(&mut arena, root, root)
            .expect("match expression parses");
        let match_body = arena
            .get(ast)
            .and_then(|node| node.as_match_body())
            .expect("match payload");

        assert!(match_body.is_expression);
        assert_eq!(match_body.entries.len(), 2);
    }
}

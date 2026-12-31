use super::binding_power::{BindingPower, BP_DEFAULT};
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
        // Self is a type, never an ordinary variable. Permit it as the
        // owner of a static call or an enum pattern.
        if !token.is_identifier()
            && !(token.kind == TokenKind::Self_ && self.peek(1).kind == TokenKind::StaticReference)
        {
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

    fn build_expression_node(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        token: &Token,
        left: Option<NodeId>,
        right: Option<NodeId>,
        operator: AstOp,
    ) -> NodeId {
        let id = arena.init_ast(
            AstKind::Expression,
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        if let Some(expr) = arena.get_mut(id).and_then(|node| node.as_expression_mut()) {
            expr.left = left;
            expr.right = right;
            expr.operator = Some(operator);
        }
        id
    }

    fn materialize_type_operand_node(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let data_type = self.parse_data_type(arena, parent, context)?;
        let span = self.current_span();
        let id = arena.init_ast(
            AstKind::TypeIdentifier,
            self.file.clone(),
            Some(context),
            Some(parent),
            span.line,
            span.column,
        );
        if let Some(node) = arena.get_mut(id) {
            node.id = data_type.typename.clone();
            node.alias = data_type.typename.clone();
            node.type_operand = Some(data_type);
        }
        Ok(id)
    }

    fn create_property_reference_node(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        token: &Token,
        head: NodeId,
        value: NodeId,
        is_static: bool,
    ) -> NodeId {
        let id = arena.init_ast(
            if is_static {
                AstKind::StaticReference
            } else {
                AstKind::ObjectReference
            },
            self.file.clone(),
            Some(context),
            Some(parent),
            token.span.line,
            token.span.column,
        );
        let value_name = arena
            .get(value)
            .map(|node| node.id.clone())
            .unwrap_or_default();
        if let Some(AstValue::PropertyReference(reference)) =
            arena.get_mut(id).map(|node| &mut node.value)
        {
            reference.head = Some(head);
            reference.value = Some(value);
            reference.name = value_name;
            reference.is_static = is_static;
        }
        id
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
        self.eat(
            TokenKind::LBrace,
            "a left curly brace '{' to start a match body",
        )?;

        // Even an empty match has a subject and must undergo coverage checks.
        let m = arena.get_mut(id).unwrap().as_match_body_mut().unwrap();
        m.is_expression = true;
        m.conditional = Some(conditional);
        while self.next().kind != TokenKind::RBrace {
            let pattern = self.parse_expression(arena, id, context)?;
            self.eat(TokenKind::Arrow, "the '=>' token in a match arm")?;
            let body = self.parse_match_arm_body(arena, id, context)?;

            if let Some(match_body) = arena.get_mut(id).and_then(|node| node.as_match_body_mut()) {
                match_body.entries.push((pattern, body));
            }

            if self.next().kind != TokenKind::RBrace {
                self.eat(TokenKind::Comma, "a comma between match arms")?;
            }
        }

        self.eat(
            TokenKind::RBrace,
            "a right curly brace '}' to end a match body",
        )?;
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
            TokenKind::Await => Some(AstOp::Await),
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

    fn parse_primary_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.next().clone();

        if token.kind == TokenKind::Comptime {
            self.cursor += 1;
            let id = self.parse_expression_with(
                arena,
                parent,
                context,
                super::binding_power::BP_PREFIX,
            )?;
            arena.get_mut(id).unwrap().flags |= crate::ast::FLAG_COMPTIME;
            return Ok(id);
        }
        if matches!(token.kind, TokenKind::Identifier | TokenKind::Self_) {
            let mut ahead = 1;
            if self.peek(1).kind == TokenKind::LBracket {
                let mut depth = 1;
                ahead += 1;
                while depth > 0 {
                    match self.peek(ahead).kind {
                        TokenKind::LBracket => depth += 1,
                        TokenKind::RBracket => depth -= 1,
                        TokenKind::Eof => return Err(self.error("PARSE-TYPE", "Unclosed bracket")),
                        _ => (),
                    }
                    ahead += 1;
                }
                if self.peek(ahead).kind == TokenKind::LParen {
                    return self.parse_function_call(arena, parent, context);
                }
                if self.peek(ahead).kind == TokenKind::StaticReference {
                    return self.materialize_type_operand_node(arena, parent, context);
                }
            }
            if self.peek(ahead).kind == TokenKind::LBrace
                && (self.peek(ahead + 2).kind == TokenKind::Colon
                    || (self.peek(ahead + 1).kind == TokenKind::RBrace
                        && token.value.starts_with(char::is_uppercase)))
            {
                return self.parse_object_literal(arena, parent, context);
            }
        }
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
            _ => self.parse_identifier_atom(arena, parent, context),
        }
    }

    pub fn parse_expression_unit(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        self.parse_primary_expression(arena, parent, context)
    }

    fn parse_prefix_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        let token = self.next().clone();
        let Some(binding_power) = self.prefix_binding_power(token.kind) else {
            return self.parse_primary_expression(arena, parent, context);
        };

        self.cursor += 1;
        let right = if matches!(
            token.kind,
            TokenKind::TypeOf | TokenKind::Typename | TokenKind::SizeOf
        ) && self.next().kind == TokenKind::LParen
            && (matches!(self.peek(1).kind, TokenKind::Tuple | TokenKind::Function)
                || self.peek(2).kind == TokenKind::LBracket)
        {
            self.cursor += 1;
            let t = self.materialize_type_operand_node(arena, parent, context)?;
            self.eat(TokenKind::RParen, "closing parenthesis after type")?;
            t
        } else {
            self.parse_expression_with(arena, parent, context, binding_power)?
        };
        let operator = Self::unary_op_for(&token).ok_or_else(|| {
            self.error_at(
                "PARSE-EXPR-003",
                "Expected a unary operator.",
                token.span.clone(),
            )
        })?;
        Ok(self.build_expression_node(arena, parent, context, &token, None, Some(right), operator))
    }

    fn parse_postfix_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        left: NodeId,
    ) -> ParseResult<NodeId> {
        match self.next().kind {
            TokenKind::LParen => self.parse_function_call_from_callee(arena, parent, context, left),
            TokenKind::LBracket => self.parse_subscript_expression(arena, parent, context, left),
            _ => Ok(left),
        }
    }

    fn parse_member_selector_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
    ) -> ParseResult<NodeId> {
        // A bracketed selector is a generic call only when the matching
        // bracket is followed by an argument list. Keep field[i] as indexing.
        if self.peek(1).kind == TokenKind::LBracket {
            let mut depth = 1;
            let mut i = 2;
            while depth > 0 {
                match self.peek(i).kind {
                    TokenKind::LBracket => depth += 1,
                    TokenKind::RBracket => depth -= 1,
                    TokenKind::Eof => {
                        return Err(self.error("PARSE-TYPE", "Unclosed member template"))
                    }
                    _ => (),
                }
                i += 1;
            }
            if self.peek(i).kind == TokenKind::LParen {
                return self.parse_function_call(arena, parent, context);
            }
        }
        self.parse_identifier_expression(arena, parent, context)
    }

    fn parse_infix_expression(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        left: NodeId,
        right_binding_power: BindingPower,
    ) -> ParseResult<NodeId> {
        let token = self.next().clone();
        self.cursor += 1;

        match token.kind {
            TokenKind::DotClass | TokenKind::StaticReference => {
                let right = self.parse_member_selector_expression(arena, parent, context)?;
                Ok(self.create_property_reference_node(
                    arena,
                    parent,
                    context,
                    &token,
                    left,
                    right,
                    token.kind == TokenKind::StaticReference,
                ))
            }
            _ if Self::assignment_op_for(&token).is_some() => {
                let right =
                    self.parse_expression_with(arena, parent, context, right_binding_power)?;
                let operator = Self::assignment_op_for(&token).ok_or_else(|| {
                    self.error_at(
                        "PARSE-EXPR-004",
                        "Expected an assignment operator.",
                        token.span.clone(),
                    )
                })?;
                Ok(self.build_expression_node(
                    arena,
                    parent,
                    context,
                    &token,
                    Some(left),
                    Some(right),
                    operator,
                ))
            }
            _ => {
                let right = if matches!(token.kind, TokenKind::As | TokenKind::InstanceOf) {
                    self.materialize_type_operand_node(arena, parent, context)?
                } else {
                    self.parse_expression_with(arena, parent, context, right_binding_power)?
                };
                let operator = Self::binary_op_for(&token).ok_or_else(|| {
                    self.error_at(
                        "PARSE-EXPR-005",
                        "Expected a binary operator.",
                        token.span.clone(),
                    )
                })?;
                Ok(self.build_expression_node(
                    arena,
                    parent,
                    context,
                    &token,
                    Some(left),
                    Some(right),
                    operator,
                ))
            }
        }
    }

    pub fn parse_expression_with(
        &mut self,
        arena: &mut AstArena,
        parent: NodeId,
        context: NodeId,
        min_bp: BindingPower,
    ) -> ParseResult<NodeId> {
        let mut left = self.parse_prefix_expression(arena, parent, context)?;

        loop {
            if let Some(postfix_bp) = self.postfix_binding_power(self.next().kind) {
                if postfix_bp < min_bp {
                    break;
                }
                left = self.parse_postfix_expression(arena, parent, context, left)?;
                continue;
            }

            let Some((left_bp, right_bp)) = self.infix_binding_power(self.next().kind) else {
                break;
            };
            if left_bp < min_bp {
                break;
            }

            left = self.parse_infix_expression(arena, parent, context, left, right_bp)?;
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
        let token = self.eat(
            TokenKind::LBracket,
            "an opening bracket for subscript access",
        )?;
        let index = self.parse_expression(arena, parent, context)?;
        self.eat(
            TokenKind::RBracket,
            "a closing bracket for subscript access",
        )?;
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
        self.parse_expression_with(arena, parent, context, BP_DEFAULT)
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
    fn parses_logical_precedence() {
        let mut parser = parser_for("alpha || beta && gamma;");
        let mut arena = AstArena::new();
        let root = arena.init_ast(AstKind::Namespace, "expr.lmk", None, None, 1, 1);

        let ast = parser
            .parse_expression(&mut arena, root, root)
            .expect("logical expression parses");
        let expr = arena
            .get(ast)
            .and_then(|node| node.as_expression())
            .expect("top expression");
        assert_eq!(expr.operator, Some(AstOp::ConditionalOr));

        let rhs = expr.right.expect("right side");
        let rhs_expr = arena
            .get(rhs)
            .and_then(|node| node.as_expression())
            .expect("right side expression");
        assert_eq!(rhs_expr.operator, Some(AstOp::ConditionalAnd));
    }

    #[test]
    fn parses_static_reference_with_nested_call() {
        let mut parser = parser_for("Console::printLine(value);");
        let mut arena = AstArena::new();
        let root = arena.init_ast(AstKind::Namespace, "expr.lmk", None, None, 1, 1);

        let ast = parser
            .parse_expression(&mut arena, root, root)
            .expect("static reference parses");
        let reference = arena
            .get(ast)
            .and_then(|node| node.as_property_reference())
            .expect("property reference");
        assert!(reference.is_static);

        let value = reference.value.expect("referenced value");
        let call = arena
            .get(value)
            .and_then(|node| node.as_function_call())
            .expect("function call payload");
        assert_eq!(call.arguments.len(), 1);
    }

    #[test]
    fn preserves_left_tied_class_member_chain() {
        let mut parser = parser_for("this.user.profile;");
        let mut arena = AstArena::new();
        let root = arena.init_ast(AstKind::Namespace, "expr.lmk", None, None, 1, 1);

        let ast = parser
            .parse_expression(&mut arena, root, root)
            .expect("member chain parses");
        let top_ref = arena
            .get(ast)
            .and_then(|node| node.as_property_reference())
            .expect("top property reference");

        let head = top_ref.head.expect("left-tied head");
        let head_ref = arena
            .get(head)
            .and_then(|node| node.as_property_reference())
            .expect("head must be previous member reference");
        assert_eq!(
            arena
                .get(head_ref.value.expect("first member value"))
                .map(|node| node.id.clone())
                .unwrap_or_default(),
            "user"
        );
        assert_eq!(
            arena
                .get(top_ref.value.expect("second member value"))
                .map(|node| node.id.clone())
                .unwrap_or_default(),
            "profile"
        );
    }

    #[test]
    fn keyword_unary_operators_bind_as_prefix() {
        let mut parser = parser_for("typeof value + 1;");
        let mut arena = AstArena::new();
        let root = arena.init_ast(AstKind::Namespace, "expr.lmk", None, None, 1, 1);

        let ast = parser
            .parse_expression(&mut arena, root, root)
            .expect("keyword-unary expression parses");
        let expr = arena
            .get(ast)
            .and_then(|node| node.as_expression())
            .expect("top expression");
        assert_eq!(expr.operator, Some(AstOp::Addition));

        let lhs = expr.left.expect("left side");
        let lhs_expr = arena
            .get(lhs)
            .and_then(|node| node.as_expression())
            .expect("left unary expression");
        assert_eq!(lhs_expr.operator, Some(AstOp::TypeOf));
    }

    #[test]
    fn parses_match_expression() {
        let mut parser =
            parser_for("match this { Some(value) => value, None => panic(\"boom\"), };");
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

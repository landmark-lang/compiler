use super::{ParseResult, Parser};
use crate::model::token::TokenKind;

impl Parser {
    /// Attributes use the current lexer's # sigil. Keep the payload on its declaration.
    pub(super) fn attributes(&mut self) -> ParseResult<Vec<(String, String)>> {
        let mut result = Vec::new();
        while self.next().kind == TokenKind::Annotation {
            self.cursor += 1;
            let key = self.eat(TokenKind::Identifier, "attribute name")?.value;
            let value = if self.next().kind == TokenKind::LParen {
                self.cursor += 1;
                let v = self
                    .eat(TokenKind::LiteralString, "attribute string")?
                    .value;
                self.eat(TokenKind::RParen, "closing parenthesis")?;
                v
            } else {
                String::new()
            };
            if result.iter().any(|(k, _)| k == &key) {
                return Err(self.error("ATTR", "Duplicate attribute"));
            }
            result.push((key, value));
        }
        Ok(result)
    }
}

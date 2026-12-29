mod delimiters;
pub use delimiters::delimiter_pairs;

use crate::config::{Diagnostic, DiagnosticDomain};
use crate::model::span::SourceSpan;
use crate::model::token::{Token, TokenKind};
use std::path::Path;

/// The complete Landmark lexer.  Mirrors `tokenize` + helpers from
/// `compiler/parser/lexer.go`, with the following improvements:
///
pub struct Lexer<'src> {
    file: String,
    bytes: &'src [u8],
    len: usize,
    pos: usize,
    line: u32,
    column: u32,
    pub diagnostics: Vec<Diagnostic>,
}

impl<'src> Lexer<'src> {
    pub fn new(source: &'src str, file: impl AsRef<Path>) -> Self {
        Self {
            file: file.as_ref().to_string_lossy().into_owned(),
            bytes: source.as_bytes(),
            len: source.len(),
            pos: 0,
            line: 1,
            column: 1,
            diagnostics: Vec::new(),
        }
    }

    // ── Internal helpers ─────────────────────────────────────────────────────

    fn span_at(&self, line: u32, col: u32, start: usize, end: usize) -> SourceSpan {
        SourceSpan::new(&self.file, line, col, start as u32, end as u32)
    }

    fn peek_byte(&self, offset: usize) -> Option<u8> {
        self.bytes.get(self.pos + offset).copied()
    }

    fn advance(&mut self) {
        self.pos += 1;
        self.column += 1;
    }

    fn handle_newline(&mut self) {
        self.line += 1;
        self.column = 1;
    }

    fn emit_error(&mut self, msg: impl Into<String>, line: u32, col: u32) {
        let span = SourceSpan::new(&self.file, line, col, self.pos as u32, self.pos as u32);
        self.diagnostics.push(Diagnostic::error(
            "LEX-001",
            DiagnosticDomain::Lexical,
            msg,
            span,
        ));
    }

    fn emit_warning(&mut self, msg: impl Into<String>, line: u32, col: u32) {
        let span = SourceSpan::new(&self.file, line, col, self.pos as u32, self.pos as u32);
        self.diagnostics.push(Diagnostic::warning(
            "LEX-WARN-001",
            DiagnosticDomain::Lexical,
            msg,
            span,
        ));
    }

    fn make_token(&self, kind: TokenKind, value: &str, start: usize, line: u32, col: u32) -> Token {
        Token {
            kind,
            value: value.to_owned(),
            span: self.span_at(line, col, start, self.pos.saturating_sub(1)),
        }
    }

    // ── Block comment ────────────────────────────────────────────────────────

    fn consume_block_comment(&mut self) {
        // We've already consumed '/' and '*'.
        let mut depth: u32 = 1;
        while self.pos < self.len {
            let ch = self.bytes[self.pos];
            if ch == b'\n' {
                self.handle_newline();
                self.pos += 1;
            } else if ch == b'/' && self.peek_byte(1) == Some(b'*') {
                depth += 1;
                self.pos += 2;
                self.column += 2;
            } else if ch == b'*' && self.peek_byte(1) == Some(b'/') {
                depth -= 1;
                self.pos += 2;
                self.column += 2;
                if depth == 0 {
                    return;
                }
            } else {
                self.pos += 1;
                self.column += 1;
            }
        }
        self.emit_error("Unterminated block comment.", self.line, self.column);
    }

    fn consume_unicode_escape(&mut self) -> String {
        let mut code = String::new();
        while self.pos < self.len && is_hex_digit(self.bytes[self.pos]) {
            code.push(self.bytes[self.pos] as char);
            self.pos += 1;
            self.column += 1;
        }

        if code.len() < 4 || code.len() > 6 {
            self.emit_warning(
                format!(
                    "Malformed Unicode codepoint 'U+{}'. Expected 4–6 hex digits.",
                    code
                ),
                self.line,
                self.column,
            );
        }

        match u32::from_str_radix(&code, 16).ok().and_then(char::from_u32) {
            Some(c) => c.to_string(),
            None => {
                self.emit_warning(
                    format!("Invalid Unicode codepoint 'U+{}'.", code),
                    self.line,
                    self.column,
                );
                "\u{FFFD}".to_owned()
            }
        }
    }

    fn consume_escaped_whitespace(&mut self) {
        while self.pos < self.len && (self.bytes[self.pos] as char).is_whitespace() {
            if self.bytes[self.pos] == b'\n' {
                self.handle_newline();
            }
            self.pos += 1;
            self.column += 1;
        }
    }

    fn consume_escape_sequence(&mut self) -> String {
        if self.pos >= self.len {
            self.emit_error(
                "Unexpected end of file after escape '\\' character.",
                self.line,
                self.column,
            );
            return String::new();
        }

        let next = self.bytes[self.pos];
        self.pos += 1;
        self.column += 1;
        match next {
            b'n' => "\n".to_owned(),
            b'r' => "\r".to_owned(),
            b't' => "\t".to_owned(),
            b'b' => "\x08".to_owned(),
            b'f' => "\x0c".to_owned(),
            b'v' => "\x0b".to_owned(),
            b'0' => "\0".to_owned(),
            b'"' => "\"".to_owned(),
            b'\'' => "'".to_owned(),
            b'\\' => "\\".to_owned(),
            b'`' => "`".to_owned(),
            b'u' => self.consume_unicode_escape(),
            ws if (ws as char).is_whitespace() => {
                self.consume_escaped_whitespace();
                String::new()
            }
            other => {
                self.emit_error(
                    format!("Unexpected escape character '{}'.", other as char),
                    self.line,
                    self.column,
                );
                String::new()
            }
        }
    }

    fn consume_whitespace_character(&mut self, ch: u8, is_multiline: bool) -> String {
        if ch == b'\n' {
            self.handle_newline();
        }
        self.pos += 1;
        if ch != b'\n' {
            self.column += 1;
        }

        if is_multiline {
            return match ch {
                b'\n' => "\n".to_owned(),
                b'\r' => "\r".to_owned(),
                b'\t' => "\t".to_owned(),
                b'\x0C' => "\x0c".to_owned(),
                b'\x08' => "\x08".to_owned(),
                b'\x0B' => "\x0b".to_owned(),
                _ => " ".to_owned(),
            };
        }

        self.column += 1;
        if ch == b' ' {
            " ".to_owned()
        } else {
            String::new()
        }
    }

    fn is_prefixed_integer(
        value: &str,
        prefixes: [&str; 2],
        pred: fn(u8) -> bool,
    ) -> Option<TokenKind> {
        if !value.starts_with(prefixes[0]) && !value.starts_with(prefixes[1]) {
            return None;
        }

        let rest = &value[2..];
        if rest.is_empty() || !rest.bytes().all(|b| pred(b) || b == b'_') {
            return None;
        }

        Some(TokenKind::LiteralInt)
    }

    fn normalized_number_candidate(value: &str) -> String {
        value.trim_start_matches(['+', '-']).replace('_', "")
    }

    fn classify_decimal_or_float(value: &str) -> Option<TokenKind> {
        let candidate = Self::normalized_number_candidate(value);
        if candidate.is_empty() {
            return None;
        }

        if value.contains('.') || value.contains('e') || value.contains('E') {
            if is_valid_float_str(&candidate) {
                return Some(TokenKind::LiteralFloat);
            }
            return None;
        }

        if candidate.bytes().all(|b| b.is_ascii_digit()) {
            Some(TokenKind::LiteralInt)
        } else {
            None
        }
    }

    fn consume_dollar_tuple_item(
        &mut self,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) {
        let mut value = String::new();
        while self.pos < self.len && self.bytes[self.pos].is_ascii_digit() {
            value.push(self.bytes[self.pos] as char);
            self.pos += 1;
            self.column += 1;
        }
        tokens.push(Token {
            kind: TokenKind::TupleItem,
            value,
            span: self.span_at(line, col, start, self.pos.saturating_sub(1)),
        });
    }

    fn consume_dollar_label_or_context(
        &mut self,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) {
        let mut value = String::new();
        while self.pos < self.len {
            let c = self.bytes[self.pos];
            if c.is_ascii_alphanumeric() || c == b'_' {
                value.push(c as char);
                self.pos += 1;
                self.column += 1;
            } else {
                break;
            }
        }
        let kind = if value == "$local" || value == "$static" || value == "$object" {
            TokenKind::LiteralContext
        } else {
            TokenKind::Label
        };
        tokens.push(Token {
            kind,
            value,
            span: self.span_at(line, col, start, self.pos.saturating_sub(1)),
        });
    }

    // ── Character / escape handling ──────────────────────────────────────────

    /// Process a single character value from inside a string or char literal.
    /// Returns the interpreted character string.  `is_multiline` is `true`
    /// when the enclosing delimiter is a backtick.
    fn handle_character(&mut self, is_multiline: bool) -> String {
        if self.pos >= self.len {
            self.emit_error(
                "Unexpected end of file in string literal.",
                self.line,
                self.column,
            );
            return String::new();
        }
        let ch = self.bytes[self.pos];

        if ch == b'\\' {
            self.pos += 1;
            self.column += 1;
            self.consume_escape_sequence()
        } else if !ch.is_ascii() {
            let width = match ch {
                0xc2..=0xdf => 2,
                0xe0..=0xef => 3,
                0xf0..=0xf4 => 4,
                _ => {
                    self.emit_error("Invalid character boundary", self.line, self.column);
                    self.pos += 1;
                    return String::new();
                }
            };
            // Source is a Rust str. Decode only this scalar, avoiding a scan
            // of the remaining file on every non-ASCII character.
            let c = std::str::from_utf8(&self.bytes[self.pos..self.pos + width])
                .unwrap()
                .chars()
                .next()
                .unwrap();
            self.pos += c.len_utf8();
            self.column += 1;
            c.to_string()
        } else if (ch as char).is_whitespace() {
            self.consume_whitespace_character(ch, is_multiline)
        } else {
            self.pos += 1;
            self.column += 1;
            (ch as char).to_string()
        }
    }

    // ── Keyword / identifier dispatch ────────────────────────────────────────

    fn keyword_or_ident(&self, value: &str) -> TokenKind {
        match value {
            "tuple" => TokenKind::Tuple,
            "sizeof" => TokenKind::SizeOf,
            "import" => TokenKind::Include,
            "as" => TokenKind::As,
            "type" => TokenKind::TypeDeclaration,
            "typename" => TokenKind::Typename,
            "typeof" => TokenKind::TypeOf,
            "is" => TokenKind::InstanceOf,
            "let" => TokenKind::Let,
            "union" => TokenKind::Union,
            "impl" => TokenKind::Implement,
            "return" => TokenKind::Return,
            "for" => TokenKind::For,
            "foreign" => TokenKind::External,
            "export" => TokenKind::Export,
            "unsafe" => TokenKind::Unsafe,
            "final" => TokenKind::Final,
            "enum" => TokenKind::Enum,
            "fn" => TokenKind::Function,
            "class" => TokenKind::Class,
            "base" => TokenKind::Base,
            "comptime" => TokenKind::Comptime,
            "break" => TokenKind::Break,
            "continue" => TokenKind::Continue,
            "forever" => TokenKind::Forever,
            "while" => TokenKind::While,
            "when" => TokenKind::When,
            "if" => TokenKind::If,
            "else" => TokenKind::Else,
            "match" => TokenKind::Match,
            "defer" => TokenKind::Defer,
            "ref" => TokenKind::Reference,
            "await" => TokenKind::Await,
            "mut" => TokenKind::Mutable,
            "this" => TokenKind::This,
            "Self" => TokenKind::Self_,
            "Base" => TokenKind::Super,
            "__declared" | "internal" | "__library__" => TokenKind::ScopeNamespace,
            "__local" | "__static" | "__object" => TokenKind::LiteralContext,
            "public" | "exclusive" | "classified" => TokenKind::ScopeClass,
            "true" | "false" => TokenKind::LiteralBoolean,
            _ => TokenKind::Identifier,
        }
    }

    // ── Numeric literal validation ────────────────────────────────────────────

    fn classify_number(value: &str) -> Option<TokenKind> {
        Self::is_prefixed_integer(value, ["0x", "0X"], is_hex_digit)
            .or_else(|| Self::is_prefixed_integer(value, ["0b", "0B"], |b| b == b'0' || b == b'1'))
            .or_else(|| Self::classify_decimal_or_float(value))
    }

    // ── Main tokenize entry ───────────────────────────────────────────────────

    fn push_token(
        &self,
        tokens: &mut Vec<Token>,
        kind: TokenKind,
        value: &str,
        start: usize,
        line: u32,
        col: u32,
    ) {
        tokens.push(self.make_token(kind, value, start, line, col));
    }

    fn consume_line_comment(&mut self) {
        while self.pos < self.len && self.bytes[self.pos] != b'\n' {
            self.pos += 1;
            self.column += 1;
        }
        if self.pos < self.len {
            self.handle_newline();
            self.pos += 1;
        }
    }

    fn consume_slash_prefixed(
        &mut self,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) {
        self.advance();
        if self.pos >= self.len {
            self.push_token(tokens, TokenKind::Divide, "/", start, line, col);
            return;
        }

        match self.bytes[self.pos] {
            b'/' => {
                self.advance();
                self.consume_line_comment();
            }
            b'*' => {
                self.advance();
                self.consume_block_comment();
            }
            b'~' => {
                self.advance();
                self.push_token(tokens, TokenKind::DivideFloor, "/~", start, line, col);
            }
            b'=' => {
                self.advance();
                self.push_token(tokens, TokenKind::AssignDivide, "/=", start, line, col);
            }
            _ => self.push_token(tokens, TokenKind::Divide, "/", start, line, col),
        }
    }

    fn consume_numeric_literal(
        &mut self,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) {
        let mut value = String::new();
        while self.pos < self.len {
            let c = self.bytes[self.pos];
            if is_hex_digit(c)
                || matches!(c, b'_' | b'x' | b'X' | b'b' | b'B' | b'e' | b'E')
                || (c == b'.' && self.peek_byte(1).is_some_and(|b| b.is_ascii_digit()))
                || (matches!(c, b'-' | b'+')
                    && value.ends_with(['e', 'E'])
                    && !value.starts_with("0x")
                    && !value.starts_with("0X"))
            {
                value.push(c as char);
                self.pos += 1;
                self.column += 1;
            } else {
                break;
            }
        }

        match Self::classify_number(&value) {
            Some(kind) => tokens.push(Token {
                kind,
                value: value.replace('_', ""),
                span: self.span_at(line, col, start, self.pos.saturating_sub(1)),
            }),
            None => self.emit_error(format!("Malformed numeric literal '{}'.", value), line, col),
        }
    }

    fn consume_string_literal(
        &mut self,
        tokens: &mut Vec<Token>,
        opener: u8,
        start: usize,
        line: u32,
        col: u32,
    ) {
        let is_multiline = opener == b'`';
        self.advance();
        let mut value = String::new();
        loop {
            if self.pos >= self.len {
                self.emit_error("Unterminated string literal.", line, col);
                break;
            }
            if self.bytes[self.pos] == opener {
                self.advance();
                break;
            }
            value.push_str(&self.handle_character(is_multiline));
        }
        tokens.push(Token {
            kind: TokenKind::LiteralString,
            value,
            span: self.span_at(line, col, start, self.pos.saturating_sub(1)),
        });
    }

    fn consume_char_literal(&mut self, tokens: &mut Vec<Token>, start: usize, line: u32, col: u32) {
        self.advance();
        let value = self.handle_character(false);
        if self.pos < self.len && self.bytes[self.pos] == b'\'' {
            self.advance();
        } else {
            self.emit_error("Character literal is too long or unterminated.", line, col);
        }
        tokens.push(Token {
            kind: TokenKind::LiteralCharacter,
            value,
            span: self.span_at(line, col, start, self.pos.saturating_sub(1)),
        });
    }

    fn consume_identifier_or_keyword(
        &mut self,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) {
        let mut value = String::new();
        while self.pos < self.len {
            let c = self.bytes[self.pos];
            if c.is_ascii_alphanumeric() || c == b'_' {
                value.push(c as char);
                self.pos += 1;
                self.column += 1;
            } else {
                break;
            }
        }

        if matches!(value.as_str(), "null" | "undefined") {
            self.emit_error(
                "Use None for Option[T], or a zero-initialized Ref[T].",
                line,
                col,
            );
        }
        let kind = self.keyword_or_ident(&value);
        tokens.push(Token {
            kind,
            value,
            span: self.span_at(line, col, start, self.pos.saturating_sub(1)),
        });
    }

    fn consume_whitespace(&mut self, ch: u8) {
        if ch == b'\n' {
            self.handle_newline();
        } else if ch == b'\t' {
            self.column += 3;
        }
        self.pos += 1;
        self.column += 1;
        if ch == b'\n' {
            self.column -= 1;
        }
    }

    fn consume_dollar_prefixed(
        &mut self,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) {
        self.advance();
        if self.pos >= self.len {
            self.emit_error("Unexpected '$' at end of file.", line, col);
            return;
        }

        let next = self.bytes[self.pos];
        if next.is_ascii_digit() {
            self.consume_dollar_tuple_item(tokens, start, line, col);
            return;
        }

        if (next as char).is_alphabetic() || next == b'_' {
            self.consume_dollar_label_or_context(tokens, start, line, col);
            return;
        }

        self.emit_error(
            format!(
                "Unexpected character '{}' after '$'. Expected a digit (tuple item) or identifier (label).",
                next as char
            ),
            line,
            col,
        );
    }

    fn consume_colon_prefixed(
        &mut self,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) {
        self.advance();
        if self.pos < self.len {
            match self.bytes[self.pos] {
                b':' => {
                    self.advance();
                    self.push_token(tokens, TokenKind::StaticReference, "::", start, line, col);
                }
                b'=' => {
                    self.advance();
                    self.push_token(tokens, TokenKind::AssignLabel, ":=", start, line, col);
                }
                _ => self.push_token(tokens, TokenKind::Colon, ":", start, line, col),
            }
        } else {
            self.push_token(tokens, TokenKind::Colon, ":", start, line, col);
        }
    }

    fn consume_equal_prefixed(
        &mut self,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) {
        self.advance();
        if self.pos < self.len {
            match self.bytes[self.pos] {
                b'=' => {
                    self.advance();
                    self.push_token(tokens, TokenKind::LogicalEquals, "==", start, line, col);
                }
                b'>' => {
                    self.advance();
                    self.push_token(tokens, TokenKind::Arrow, "=>", start, line, col);
                }
                _ => self.push_token(tokens, TokenKind::AssignEqual, "=", start, line, col),
            }
        } else {
            self.push_token(tokens, TokenKind::AssignEqual, "=", start, line, col);
        }
    }

    fn consume_assign_pair(
        &mut self,
        tokens: &mut Vec<Token>,
        op: u8,
        plain: TokenKind,
        assign: TokenKind,
        start: usize,
        line: u32,
        col: u32,
    ) {
        self.advance();
        if self.pos < self.len && self.bytes[self.pos] == b'=' {
            self.advance();
            let mut s = String::new();
            s.push(op as char);
            s.push('=');
            self.push_token(tokens, assign, &s, start, line, col);
        } else {
            let mut s = String::new();
            s.push(op as char);
            self.push_token(tokens, plain, &s, start, line, col);
        }
    }

    fn consume_pipe_or(&mut self, tokens: &mut Vec<Token>, start: usize, line: u32, col: u32) {
        self.advance();
        if self.pos < self.len && self.bytes[self.pos] == b'|' {
            self.advance();
            self.push_token(tokens, TokenKind::LogicalOr, "||", start, line, col);
        } else {
            self.push_token(tokens, TokenKind::BitwiseOr, "|", start, line, col);
        }
    }

    fn consume_amp_or_and(&mut self, tokens: &mut Vec<Token>, start: usize, line: u32, col: u32) {
        self.advance();
        if self.pos < self.len && self.bytes[self.pos] == b'&' {
            self.advance();
            self.push_token(tokens, TokenKind::LogicalAnd, "&&", start, line, col);
        } else {
            self.push_token(tokens, TokenKind::BitwiseAnd, "&", start, line, col);
        }
    }

    fn consume_lesser(&mut self, tokens: &mut Vec<Token>, start: usize, line: u32, col: u32) {
        self.advance();
        if self.pos < self.len {
            match self.bytes[self.pos] {
                b'=' => {
                    self.advance();
                    self.push_token(tokens, TokenKind::LesserOrEqual, "<=", start, line, col);
                }
                b'<' => {
                    self.advance();
                    self.push_token(tokens, TokenKind::BitwiseLShift, "<<", start, line, col);
                }
                _ => self.push_token(tokens, TokenKind::Lesser, "<", start, line, col),
            }
        } else {
            self.push_token(tokens, TokenKind::Lesser, "<", start, line, col);
        }
    }

    fn consume_greater(&mut self, tokens: &mut Vec<Token>, start: usize, line: u32, col: u32) {
        self.advance();
        if self.pos < self.len {
            match self.bytes[self.pos] {
                b'=' => {
                    self.advance();
                    self.push_token(tokens, TokenKind::GreaterOrEqual, ">=", start, line, col);
                }
                b'>' => {
                    self.advance();
                    self.push_token(tokens, TokenKind::BitwiseRShift, ">>", start, line, col);
                }
                _ => self.push_token(tokens, TokenKind::Greater, ">", start, line, col),
            }
        } else {
            self.push_token(tokens, TokenKind::Greater, ">", start, line, col);
        }
    }

    fn consume_single_char_token(
        &mut self,
        tokens: &mut Vec<Token>,
        kind: TokenKind,
        text: &str,
        start: usize,
        line: u32,
        col: u32,
    ) {
        self.advance();
        self.push_token(tokens, kind, text, start, line, col);
    }

    fn emit_unexpected_character(&mut self, ch: u8, line: u32, col: u32) {
        self.emit_error(
            format!(
                "Unexpected character '{}'. This character cannot be used in any Landmark token.",
                ch as char
            ),
            line,
            col,
        );
        self.advance();
    }

    fn tokenize_trivia(
        &mut self,
        ch: u8,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) -> bool {
        match ch {
            b'/' => {
                self.consume_slash_prefixed(tokens, start, line, col);
                true
            }
            ch if (ch as char).is_whitespace() => {
                self.consume_whitespace(ch);
                true
            }
            _ => false,
        }
    }

    fn tokenize_literal_or_identifier(
        &mut self,
        ch: u8,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) -> bool {
        match ch {
            ch if ch.is_ascii_digit() => {
                self.consume_numeric_literal(tokens, start, line, col);
                true
            }
            b'"' | b'`' => {
                self.consume_string_literal(tokens, ch, start, line, col);
                true
            }
            b'\'' => {
                self.consume_char_literal(tokens, start, line, col);
                true
            }
            ch if ch.is_ascii_alphabetic() || ch == b'_' => {
                self.consume_identifier_or_keyword(tokens, start, line, col);
                true
            }
            _ => false,
        }
    }

    fn tokenize_symbol_token(
        &mut self,
        ch: u8,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) -> bool {
        match ch {
            b'$' => {
                self.consume_dollar_prefixed(tokens, start, line, col);
                true
            }
            b':' => {
                self.consume_colon_prefixed(tokens, start, line, col);
                true
            }
            b';' => {
                self.advance();
                self.push_token(tokens, TokenKind::Semicolon, ";", start, line, col);
                true
            }
            b'=' => {
                self.consume_equal_prefixed(tokens, start, line, col);
                true
            }
            b',' => {
                self.consume_single_char_token(tokens, TokenKind::Comma, ",", start, line, col);
                true
            }
            b'#' => {
                self.consume_single_char_token(
                    tokens,
                    TokenKind::Annotation,
                    "#",
                    start,
                    line,
                    col,
                );
                true
            }
            b'.' => {
                self.consume_single_char_token(tokens, TokenKind::DotClass, ".", start, line, col);
                true
            }
            b'?' => {
                self.consume_single_char_token(
                    tokens,
                    TokenKind::GenericWildcard,
                    "?",
                    start,
                    line,
                    col,
                );
                true
            }
            _ => false,
        }
    }

    fn tokenize_operator_token(
        &mut self,
        ch: u8,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) -> bool {
        self.tokenize_additive_operator(ch, tokens, start, line, col)
            || self.tokenize_multiplicative_operator(ch, tokens, start, line, col)
            || self.tokenize_bitwise_operator(ch, tokens, start, line, col)
            || self.tokenize_comparison_operator(ch, tokens, start, line, col)
    }

    fn tokenize_additive_operator(
        &mut self,
        ch: u8,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) -> bool {
        match ch {
            b'+' => {
                self.consume_assign_pair(
                    tokens,
                    b'+',
                    TokenKind::Plus,
                    TokenKind::AssignPlus,
                    start,
                    line,
                    col,
                );
                true
            }
            b'-' => {
                self.consume_assign_pair(
                    tokens,
                    b'-',
                    TokenKind::Minus,
                    TokenKind::AssignMinus,
                    start,
                    line,
                    col,
                );
                true
            }
            _ => false,
        }
    }

    fn tokenize_multiplicative_operator(
        &mut self,
        ch: u8,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) -> bool {
        match ch {
            b'*' => {
                self.consume_assign_pair(
                    tokens,
                    b'*',
                    TokenKind::Multiply,
                    TokenKind::AssignMultiply,
                    start,
                    line,
                    col,
                );
                true
            }
            b'%' => {
                self.consume_assign_pair(
                    tokens,
                    b'%',
                    TokenKind::Modulus,
                    TokenKind::AssignModulus,
                    start,
                    line,
                    col,
                );
                true
            }
            b'!' => {
                self.consume_assign_pair(
                    tokens,
                    b'!',
                    TokenKind::Not,
                    TokenKind::LogicalNot,
                    start,
                    line,
                    col,
                );
                true
            }
            _ => false,
        }
    }

    fn tokenize_bitwise_operator(
        &mut self,
        ch: u8,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) -> bool {
        match ch {
            b'^' => {
                self.consume_single_char_token(
                    tokens,
                    TokenKind::BitwiseXor,
                    "^",
                    start,
                    line,
                    col,
                );
                true
            }
            b'|' => {
                self.consume_pipe_or(tokens, start, line, col);
                true
            }
            b'&' => {
                self.consume_amp_or_and(tokens, start, line, col);
                true
            }
            _ => false,
        }
    }

    fn tokenize_comparison_operator(
        &mut self,
        ch: u8,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) -> bool {
        match ch {
            b'<' => {
                self.consume_lesser(tokens, start, line, col);
                true
            }
            b'>' => {
                self.consume_greater(tokens, start, line, col);
                true
            }
            _ => false,
        }
    }

    fn tokenize_group_token(
        &mut self,
        ch: u8,
        tokens: &mut Vec<Token>,
        start: usize,
        line: u32,
        col: u32,
    ) -> bool {
        match ch {
            b'(' => {
                self.consume_single_char_token(tokens, TokenKind::LParen, "(", start, line, col);
                true
            }
            b')' => {
                self.consume_single_char_token(tokens, TokenKind::RParen, ")", start, line, col);
                true
            }
            b'[' => {
                self.consume_single_char_token(tokens, TokenKind::LBracket, "[", start, line, col);
                true
            }
            b']' => {
                self.consume_single_char_token(tokens, TokenKind::RBracket, "]", start, line, col);
                true
            }
            b'{' => {
                self.consume_single_char_token(tokens, TokenKind::LBrace, "{", start, line, col);
                true
            }
            b'}' => {
                self.consume_single_char_token(tokens, TokenKind::RBrace, "}", start, line, col);
                true
            }
            _ => false,
        }
    }

    fn tokenize_current(&mut self, tokens: &mut Vec<Token>) {
        let ch = self.bytes[self.pos];
        let start = self.pos;
        let tok_line = self.line;
        let tok_col = self.column;

        if self.tokenize_trivia(ch, tokens, start, tok_line, tok_col) {
            return;
        }
        if self.tokenize_literal_or_identifier(ch, tokens, start, tok_line, tok_col) {
            return;
        }
        if self.tokenize_symbol_token(ch, tokens, start, tok_line, tok_col) {
            return;
        }
        if self.tokenize_operator_token(ch, tokens, start, tok_line, tok_col) {
            return;
        }
        if self.tokenize_group_token(ch, tokens, start, tok_line, tok_col) {
            return;
        }

        self.emit_unexpected_character(ch, tok_line, tok_col);
    }

    pub fn tokenize(&mut self) -> Vec<Token> {
        let mut tokens: Vec<Token> = Vec::with_capacity(64);

        while self.pos < self.len {
            self.tokenize_current(&mut tokens);
        }

        let eof_span = SourceSpan::new(
            &self.file,
            self.line,
            self.column,
            self.pos as u32,
            self.pos as u32,
        );
        tokens.push(Token::eof(eof_span));
        tokens
    }
}

// ── Pure helper functions ─────────────────────────────────────────────────────

fn is_hex_digit(b: u8) -> bool {
    b.is_ascii_digit() || matches!(b, b'a'..=b'f' | b'A'..=b'F')
}

fn is_valid_float_str(s: &str) -> bool {
    s.parse::<f64>().is_ok()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn lex(src: &str) -> Vec<Token> {
        let mut l = Lexer::new(src, "test.lmk");
        l.tokenize()
    }

    fn kinds(src: &str) -> Vec<TokenKind> {
        lex(src).into_iter().map(|t| t.kind).collect()
    }

    #[test]
    fn empty_file_produces_only_eof() {
        assert_eq!(kinds(""), vec![TokenKind::Eof]);
    }

    #[test]
    fn line_comment_skipped() {
        let ks = kinds("// hello\nfn");
        assert_eq!(ks, vec![TokenKind::Function, TokenKind::Eof]);
    }

    #[test]
    fn block_comment_nested() {
        let ks = kinds("/* a /* b */ c */ fn");
        assert_eq!(ks, vec![TokenKind::Function, TokenKind::Eof]);
    }

    #[test]
    fn integer_literal() {
        let tokens = lex("42");
        assert_eq!(tokens[0].kind, TokenKind::LiteralInt);
        assert_eq!(tokens[0].value, "42");
    }

    #[test]
    fn float_literal() {
        let tokens = lex("3.14");
        assert_eq!(tokens[0].kind, TokenKind::LiteralFloat);
    }

    #[test]
    fn string_literal() {
        let tokens = lex("\"hello\"");
        assert_eq!(tokens[0].kind, TokenKind::LiteralString);
        assert_eq!(tokens[0].value, "hello");
    }

    #[test]
    fn keywords() {
        let ks = kinds("fn class base impl import");
        assert_eq!(
            ks,
            vec![
                TokenKind::Function,
                TokenKind::Class,
                TokenKind::Base,
                TokenKind::Implement,
                TokenKind::Include,
                TokenKind::Eof,
            ]
        );
    }

    #[test]
    fn right_bracket_is_rbracket_not_lbracket() {
        // Bug fix regression test — Go emitted LBracket for `]`.
        let ks = kinds("[1]");
        assert_eq!(
            ks,
            vec![
                TokenKind::LBracket,
                TokenKind::LiteralInt,
                TokenKind::RBracket, // fixed
                TokenKind::Eof,
            ]
        );
    }

    #[test]
    fn static_reference_and_assign_label() {
        let ks = kinds(":: :=");
        assert_eq!(
            ks,
            vec![
                TokenKind::StaticReference,
                TokenKind::AssignLabel,
                TokenKind::Eof
            ]
        );
    }

    #[test]
    fn arrow_and_logical_eq() {
        let ks = kinds("=> ==");
        assert_eq!(
            ks,
            vec![TokenKind::Arrow, TokenKind::LogicalEquals, TokenKind::Eof]
        );
    }

    #[test]
    fn tuple_item() {
        let ks = kinds("$0");
        assert_eq!(ks, vec![TokenKind::TupleItem, TokenKind::Eof]);
    }

    #[test]
    fn label() {
        let ks = kinds("$loop");
        assert_eq!(ks, vec![TokenKind::Label, TokenKind::Eof]);
    }
}

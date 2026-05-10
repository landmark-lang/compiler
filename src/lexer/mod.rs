use crate::config::{Diagnostic, DiagnosticDomain};
use crate::model::span::SourceSpan;
use crate::model::token::{Token, TokenKind};
use std::path::Path;

/// The complete Landmark lexer.  Mirrors `tokenize` + helpers from
/// `compiler/parser/lexer.go`, with the following improvements:
///
/// - Fixed bug: `]` is now emitted as `TokenKind::RBracket` (not `LBracket`).
/// - Diagnostics are returned as structured `Diagnostic` values; no
///   `process::exit` is called from inside the lexer.
/// - Source positions (line / column / start / end) are tracked for every
///   token.
pub struct Lexer<'src> {
    source: &'src str,
    file: String,
    bytes: &'src [u8],
    len: usize,
    pos: usize,
    line: u32,
    column: u32,
    /// Whether we are currently inside a generic-angle (`<…>`) context.
    reading_type_identifier: bool,
    /// Count of unmatched `<` while inside a type-identifier context.
    lesser_depth: u32,
    pub diagnostics: Vec<Diagnostic>,
}

impl<'src> Lexer<'src> {
    pub fn new(source: &'src str, file: impl AsRef<Path>) -> Self {
        Self {
            source,
            file: file.as_ref().to_string_lossy().into_owned(),
            bytes: source.as_bytes(),
            len: source.len(),
            pos: 0,
            line: 1,
            column: 1,
            reading_type_identifier: false,
            lesser_depth: 0,
            diagnostics: Vec::new(),
        }
    }

    // ── Internal helpers ─────────────────────────────────────────────────────

    fn span(&self, start: usize, end: usize) -> SourceSpan {
        SourceSpan::new(&self.file, self.line, self.column, start as u32, end as u32)
    }

    fn span_at(&self, line: u32, col: u32, start: usize, end: usize) -> SourceSpan {
        SourceSpan::new(&self.file, line, col, start as u32, end as u32)
    }

    fn peek_byte(&self, offset: usize) -> Option<u8> {
        self.bytes.get(self.pos + offset).copied()
    }

    fn current(&self) -> u8 {
        self.bytes[self.pos]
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
        self.diagnostics
            .push(Diagnostic::error("LEX-001", DiagnosticDomain::Lexical, msg, span));
    }

    fn emit_warning(&mut self, msg: impl Into<String>, line: u32, col: u32) {
        let span = SourceSpan::new(&self.file, line, col, self.pos as u32, self.pos as u32);
        self.diagnostics
            .push(Diagnostic::warning("LEX-WARN-001", DiagnosticDomain::Lexical, msg, span));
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

    // ── Character / escape handling ──────────────────────────────────────────

    /// Process a single character value from inside a string or char literal.
    /// Returns the interpreted character string.  `is_multiline` is `true`
    /// when the enclosing delimiter is a backtick.
    fn handle_character(&mut self, is_multiline: bool) -> String {
        if self.pos >= self.len {
            self.emit_error("Unexpected end of file in string literal.", self.line, self.column);
            return String::new();
        }
        let ch = self.bytes[self.pos];

        if ch == b'\\' {
            // Escape sequence.
            self.pos += 1;
            self.column += 1;
            if self.pos >= self.len {
                self.emit_error("Unexpected end of file after escape '\\' character.", self.line, self.column);
                return String::new();
            }
            let next = self.bytes[self.pos];
            self.pos += 1;
            self.column += 1;
            match next {
                b'n' => "\\n".to_owned(),
                b'r' => "\\r".to_owned(),
                b't' => "\\t".to_owned(),
                b'b' => "\\b".to_owned(),
                b'f' => "\\f".to_owned(),
                b'v' => "\\v".to_owned(),
                b'0' => "\\0".to_owned(),
                b'"' => "\"".to_owned(),
                b'\'' => "'".to_owned(),
                b'\\' => "\\".to_owned(),
                b'`' => "`".to_owned(),
                b'u' => {
                    // Unicode escape: consume hex digits.
                    let mut code = String::new();
                    while self.pos < self.len && is_hex_digit(self.bytes[self.pos]) {
                        code.push(self.bytes[self.pos] as char);
                        self.pos += 1;
                        self.column += 1;
                    }
                    if code.len() < 4 || code.len() > 6 {
                        self.emit_warning(
                            format!("Malformed Unicode codepoint 'U+{}'. Expected 4–6 hex digits.", code),
                            self.line,
                            self.column,
                        );
                    }
                    match u32::from_str_radix(&code, 16)
                        .ok()
                        .and_then(char::from_u32)
                    {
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
                ws if (ws as char).is_whitespace() => {
                    // Escape + whitespace → consume all adjacent whitespace.
                    while self.pos < self.len && (self.bytes[self.pos] as char).is_whitespace() {
                        if self.bytes[self.pos] == b'\n' {
                            self.handle_newline();
                        }
                        self.pos += 1;
                        self.column += 1;
                    }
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
        } else if (ch as char).is_whitespace() {
            if ch == b'\n' {
                self.handle_newline();
            }
            self.pos += 1;
            if ch != b'\n' {
                self.column += 1;
            }
            if is_multiline {
                match ch {
                    b'\n' => "\\n".to_owned(),
                    b'\r' => "\\r".to_owned(),
                    b'\t' => "\\t".to_owned(),
                    b'\x0C' => "\\f".to_owned(),
                    b'\x08' => "\\b".to_owned(),
                    b'\x0B' => "\\v".to_owned(),
                    _ => " ".to_owned(),
                }
            } else {
                self.column += 1;
                if ch == b' ' { " ".to_owned() } else { String::new() }
            }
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
            "mut" => TokenKind::Mutable,
            "this" => TokenKind::This,
            "Self" => TokenKind::Self_,
            "Base" => TokenKind::Super,
            "__declared" | "internal" => TokenKind::ScopeNamespace,
            "__local" | "__static" | "__object" => TokenKind::LiteralContext,
            "public" | "exclusive" | "classified" => TokenKind::ScopeClass,
            "true" | "false" => TokenKind::LiteralBoolean,
            "null" | "undefined" => TokenKind::LiteralNull,
            _ => TokenKind::Identifier,
        }
    }

    // ── Numeric literal validation ────────────────────────────────────────────

    fn classify_number(value: &str) -> Option<TokenKind> {
        // Hex literal
        if value.starts_with("0x") || value.starts_with("0X") {
            let rest = &value[2..];
            if rest.is_empty() || !rest.bytes().all(|b| is_hex_digit(b) || b == b'_') {
                return None;
            }
            return Some(TokenKind::LiteralInt);
        }
        // Binary literal
        if value.starts_with("0b") || value.starts_with("0B") {
            let rest = &value[2..];
            if rest.is_empty() || !rest.bytes().all(|b| b == b'0' || b == b'1' || b == b'_') {
                return None;
            }
            return Some(TokenKind::LiteralInt);
        }
        // Float: contains a dot or exponent
        if value.contains('.') || value.contains('e') || value.contains('E') {
            // Must match: optional sign, digits, optional '.' digits, optional exponent
            let v = value.trim_start_matches(['+', '-']);
            let v = v.replace('_', "");
            if is_valid_float_str(&v) {
                return Some(TokenKind::LiteralFloat);
            }
            return None;
        }
        // Integer
        let v = value.trim_start_matches(['+', '-']);
        let v = v.replace('_', "");
        if v.is_empty() {
            return None;
        }
        if v.bytes().all(|b| b.is_ascii_digit()) {
            return Some(TokenKind::LiteralInt);
        }
        None
    }

    // ── Main tokenize entry ───────────────────────────────────────────────────

    pub fn tokenize(&mut self) -> Vec<Token> {
        let mut tokens: Vec<Token> = Vec::with_capacity(64);

        while self.pos < self.len {
            let ch = self.bytes[self.pos];
            let start = self.pos;
            let tok_line = self.line;
            let tok_col = self.column;

            match ch {
                // ─ Comments and division operators ───────────────────────────
                b'/' => {
                    self.advance();
                    if self.pos >= self.len {
                        tokens.push(self.make_token(TokenKind::Divide, "/", start, tok_line, tok_col));
                        break;
                    }
                    match self.bytes[self.pos] {
                        b'/' => {
                            // Line comment — consume until newline.
                            self.advance();
                            while self.pos < self.len && self.bytes[self.pos] != b'\n' {
                                self.pos += 1;
                                self.column += 1;
                            }
                            if self.pos < self.len {
                                self.handle_newline();
                                self.pos += 1;
                            }
                        }
                        b'*' => {
                            self.advance();
                            self.consume_block_comment();
                        }
                        b'~' => {
                            self.advance();
                            tokens.push(self.make_token(TokenKind::DivideFloor, "/~", start, tok_line, tok_col));
                        }
                        b'=' => {
                            self.advance();
                            tokens.push(self.make_token(TokenKind::AssignDivide, "/=", start, tok_line, tok_col));
                        }
                        _ => {
                            tokens.push(self.make_token(TokenKind::Divide, "/", start, tok_line, tok_col));
                        }
                    }
                }

                // ─ Numeric literals ──────────────────────────────────────────
                ch if ch.is_ascii_digit() => {
                    let mut value = String::new();
                    while self.pos < self.len {
                        let c = self.bytes[self.pos];
                        if is_hex_digit(c) || c == b'_' || c == b'.' || c == b'-' || c == b'+' || c == b'x' || c == b'X' || c == b'b' || c == b'B' || c == b'e' || c == b'E' {
                            value.push(c as char);
                            self.pos += 1;
                            self.column += 1;
                        } else {
                            break;
                        }
                    }
                    match Self::classify_number(&value) {
                        Some(kind) => {
                            let clean = value.replace('_', "");
                            tokens.push(Token {
                                kind,
                                value: clean,
                                span: self.span_at(tok_line, tok_col, start, self.pos.saturating_sub(1)),
                            });
                        }
                        None => {
                            self.emit_error(
                                format!("Malformed numeric literal '{}'.", value),
                                tok_line,
                                tok_col,
                            );
                        }
                    }
                }

                // ─ String literals ───────────────────────────────────────────
                b'"' | b'`' => {
                    let opener = ch;
                    let is_multiline = opener == b'`';
                    self.advance();
                    let mut value = String::new();
                    loop {
                        if self.pos >= self.len {
                            self.emit_error("Unterminated string literal.", tok_line, tok_col);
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
                        span: self.span_at(tok_line, tok_col, start, self.pos.saturating_sub(1)),
                    });
                }

                // ─ Character literals ────────────────────────────────────────
                b'\'' => {
                    self.advance();
                    let value = self.handle_character(false);
                    if self.pos < self.len && self.bytes[self.pos] == b'\'' {
                        self.advance();
                    } else {
                        self.emit_error("Character literal is too long or unterminated.", tok_line, tok_col);
                    }
                    tokens.push(Token {
                        kind: TokenKind::LiteralCharacter,
                        value,
                        span: self.span_at(tok_line, tok_col, start, self.pos.saturating_sub(1)),
                    });
                }

                // ─ Identifiers and keywords ──────────────────────────────────
                ch if (ch as char).is_alphabetic() || ch == b'_' => {
                    let mut value = String::new();
                    while self.pos < self.len {
                        let c = self.bytes[self.pos];
                        if (c as char).is_alphanumeric() || c == b'_' {
                            value.push(c as char);
                            self.pos += 1;
                            self.column += 1;
                        } else {
                            break;
                        }
                    }
                    // Track generic-angle context.
                    if self.pos < self.len && self.bytes[self.pos] == b'<' {
                        self.reading_type_identifier = !self.reading_type_identifier;
                    }
                    let kind = self.keyword_or_ident(&value);
                    tokens.push(Token {
                        kind,
                        value,
                        span: self.span_at(tok_line, tok_col, start, self.pos.saturating_sub(1)),
                    });
                }

                // ─ Whitespace ────────────────────────────────────────────────
                ch if (ch as char).is_whitespace() => {
                    if ch == b'\n' {
                        self.handle_newline();
                    } else if ch == b'\t' {
                        self.column += 3; // tab counts as 4 columns total (1 advance below)
                    }
                    self.pos += 1;
                    self.column += 1;
                    if ch == b'\n' {
                        // column was reset to 1 by handle_newline; undo the +1
                        self.column -= 1;
                    }
                }

                // ─ $ — tuple item or label/lifetime ─────────────────────────
                b'$' => {
                    self.advance();
                    if self.pos >= self.len {
                        self.emit_error("Unexpected '$' at end of file.", tok_line, tok_col);
                        continue;
                    }
                    let next = self.bytes[self.pos];
                    if next.is_ascii_digit() {
                        let mut value = String::new();
                        while self.pos < self.len && self.bytes[self.pos].is_ascii_digit() {
                            value.push(self.bytes[self.pos] as char);
                            self.pos += 1;
                            self.column += 1;
                        }
                        tokens.push(Token {
                            kind: TokenKind::TupleItem,
                            value,
                            span: self.span_at(tok_line, tok_col, start, self.pos.saturating_sub(1)),
                        });
                    } else if (next as char).is_alphabetic() || next == b'_' {
                        let mut value = String::new();
                        while self.pos < self.len {
                            let c = self.bytes[self.pos];
                            if (c as char).is_alphanumeric() || c == b'_' {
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
                            span: self.span_at(tok_line, tok_col, start, self.pos.saturating_sub(1)),
                        });
                    } else {
                        self.emit_error(
                            format!("Unexpected character '{}' after '$'. Expected a digit (tuple item) or identifier (label).", next as char),
                            tok_line,
                            tok_col,
                        );
                    }
                }

                // ─ : :: := ───────────────────────────────────────────────────
                b':' => {
                    self.advance();
                    if self.pos < self.len {
                        match self.bytes[self.pos] {
                            b':' => {
                                self.advance();
                                tokens.push(self.make_token(TokenKind::StaticReference, "::", start, tok_line, tok_col));
                            }
                            b'=' => {
                                self.advance();
                                tokens.push(self.make_token(TokenKind::AssignLabel, ":=", start, tok_line, tok_col));
                            }
                            _ => {
                                tokens.push(self.make_token(TokenKind::Colon, ":", start, tok_line, tok_col));
                            }
                        }
                    } else {
                        tokens.push(self.make_token(TokenKind::Colon, ":", start, tok_line, tok_col));
                    }
                }

                b';' => {
                    self.advance();
                    self.lesser_depth = 0;
                    tokens.push(self.make_token(TokenKind::Semicolon, ";", start, tok_line, tok_col));
                }

                // ─ = == => ───────────────────────────────────────────────────
                b'=' => {
                    self.advance();
                    if self.pos < self.len {
                        match self.bytes[self.pos] {
                            b'=' => {
                                self.advance();
                                tokens.push(self.make_token(TokenKind::LogicalEquals, "==", start, tok_line, tok_col));
                            }
                            b'>' => {
                                self.advance();
                                tokens.push(self.make_token(TokenKind::Arrow, "=>", start, tok_line, tok_col));
                            }
                            _ => {
                                tokens.push(self.make_token(TokenKind::AssignEqual, "=", start, tok_line, tok_col));
                            }
                        }
                    } else {
                        tokens.push(self.make_token(TokenKind::AssignEqual, "=", start, tok_line, tok_col));
                    }
                }

                b',' => {
                    self.advance();
                    tokens.push(self.make_token(TokenKind::Comma, ",", start, tok_line, tok_col));
                }

                b'#' => {
                    self.advance();
                    tokens.push(self.make_token(TokenKind::Annotation, "#", start, tok_line, tok_col));
                }

                b'.' => {
                    self.advance();
                    tokens.push(self.make_token(TokenKind::DotClass, ".", start, tok_line, tok_col));
                }

                // ─ + += ──────────────────────────────────────────────────────
                b'+' => {
                    self.advance();
                    if self.pos < self.len && self.bytes[self.pos] == b'=' {
                        self.advance();
                        tokens.push(self.make_token(TokenKind::AssignPlus, "+=", start, tok_line, tok_col));
                    } else {
                        tokens.push(self.make_token(TokenKind::Plus, "+", start, tok_line, tok_col));
                    }
                }

                // ─ - -= ──────────────────────────────────────────────────────
                b'-' => {
                    self.advance();
                    if self.pos < self.len && self.bytes[self.pos] == b'=' {
                        self.advance();
                        tokens.push(self.make_token(TokenKind::AssignMinus, "-=", start, tok_line, tok_col));
                    } else {
                        tokens.push(self.make_token(TokenKind::Minus, "-", start, tok_line, tok_col));
                    }
                }

                // ─ * *= ──────────────────────────────────────────────────────
                b'*' => {
                    self.advance();
                    if self.pos < self.len && self.bytes[self.pos] == b'=' {
                        self.advance();
                        tokens.push(self.make_token(TokenKind::AssignMultiply, "*=", start, tok_line, tok_col));
                    } else {
                        tokens.push(self.make_token(TokenKind::Multiply, "*", start, tok_line, tok_col));
                    }
                }

                // ─ % %= ──────────────────────────────────────────────────────
                b'%' => {
                    self.advance();
                    if self.pos < self.len && self.bytes[self.pos] == b'=' {
                        self.advance();
                        tokens.push(self.make_token(TokenKind::AssignModulus, "%=", start, tok_line, tok_col));
                    } else {
                        tokens.push(self.make_token(TokenKind::Modulus, "%", start, tok_line, tok_col));
                    }
                }

                // ─ ! != ──────────────────────────────────────────────────────
                b'!' => {
                    self.advance();
                    if self.pos < self.len && self.bytes[self.pos] == b'=' {
                        self.advance();
                        tokens.push(self.make_token(TokenKind::LogicalNot, "!=", start, tok_line, tok_col));
                    } else {
                        tokens.push(self.make_token(TokenKind::Not, "!", start, tok_line, tok_col));
                    }
                }

                b'^' => {
                    self.advance();
                    tokens.push(self.make_token(TokenKind::BitwiseXor, "^", start, tok_line, tok_col));
                }

                // ─ | || ──────────────────────────────────────────────────────
                b'|' => {
                    self.advance();
                    if self.pos < self.len && self.bytes[self.pos] == b'|' {
                        self.advance();
                        tokens.push(self.make_token(TokenKind::LogicalOr, "||", start, tok_line, tok_col));
                    } else {
                        tokens.push(self.make_token(TokenKind::BitwiseOr, "|", start, tok_line, tok_col));
                    }
                }

                // ─ & && ──────────────────────────────────────────────────────
                b'&' => {
                    self.advance();
                    if self.pos < self.len && self.bytes[self.pos] == b'&' {
                        self.advance();
                        tokens.push(self.make_token(TokenKind::LogicalAnd, "&&", start, tok_line, tok_col));
                    } else {
                        tokens.push(self.make_token(TokenKind::BitwiseAnd, "&", start, tok_line, tok_col));
                    }
                }

                // ─ < <= << ───────────────────────────────────────────────────
                b'<' => {
                    self.advance();
                    if self.pos < self.len {
                        match self.bytes[self.pos] {
                            b'=' => {
                                self.advance();
                                tokens.push(self.make_token(TokenKind::LesserOrEqual, "<=", start, tok_line, tok_col));
                            }
                            b'<' => {
                                self.advance();
                                tokens.push(self.make_token(TokenKind::BitwiseLShift, "<<", start, tok_line, tok_col));
                            }
                            _ => {
                                self.lesser_depth += 1;
                                tokens.push(self.make_token(TokenKind::Lesser, "<", start, tok_line, tok_col));
                            }
                        }
                    } else {
                        self.lesser_depth += 1;
                        tokens.push(self.make_token(TokenKind::Lesser, "<", start, tok_line, tok_col));
                    }
                }

                // ─ > >= >> ───────────────────────────────────────────────────
                b'>' => {
                    self.advance();
                    if self.pos < self.len {
                        match self.bytes[self.pos] {
                            b'=' => {
                                self.advance();
                                tokens.push(self.make_token(TokenKind::GreaterOrEqual, ">=", start, tok_line, tok_col));
                            }
                            b'>' => {
                                if self.lesser_depth > 0 && self.reading_type_identifier {
                                    // Inside a generic-angle context: emit single `>`.
                                    self.lesser_depth -= 1;
                                    if self.lesser_depth == 0 {
                                        self.reading_type_identifier = false;
                                    }
                                    tokens.push(self.make_token(TokenKind::Greater, ">", start, tok_line, tok_col));
                                } else {
                                    self.advance();
                                    tokens.push(self.make_token(TokenKind::BitwiseRShift, ">>", start, tok_line, tok_col));
                                }
                            }
                            _ => {
                                if self.lesser_depth > 0 {
                                    self.lesser_depth += 1;
                                }
                                tokens.push(self.make_token(TokenKind::Greater, ">", start, tok_line, tok_col));
                            }
                        }
                    } else {
                        tokens.push(self.make_token(TokenKind::Greater, ">", start, tok_line, tok_col));
                    }
                }

                b'(' => {
                    self.advance();
                    tokens.push(self.make_token(TokenKind::LParen, "(", start, tok_line, tok_col));
                }
                b')' => {
                    self.advance();
                    tokens.push(self.make_token(TokenKind::RParen, ")", start, tok_line, tok_col));
                }
                b'[' => {
                    self.advance();
                    tokens.push(self.make_token(TokenKind::LBracket, "[", start, tok_line, tok_col));
                }
                b']' => {
                    // Bug fix vs Go: was incorrectly emitting TokenLBracket here.
                    self.advance();
                    tokens.push(self.make_token(TokenKind::RBracket, "]", start, tok_line, tok_col));
                }
                b'{' => {
                    self.advance();
                    tokens.push(self.make_token(TokenKind::LBrace, "{", start, tok_line, tok_col));
                }
                b'}' => {
                    self.advance();
                    tokens.push(self.make_token(TokenKind::RBrace, "}", start, tok_line, tok_col));
                }
                b'?' => {
                    self.advance();
                    tokens.push(self.make_token(TokenKind::GenericWildcard, "?", start, tok_line, tok_col));
                }

                other => {
                    self.emit_error(
                        format!("Unexpected character '{}'. This character cannot be used in any Landmark token.", other as char),
                        tok_line,
                        tok_col,
                    );
                    self.advance();
                }
            }
        }

        let eof_span = SourceSpan::new(&self.file, self.line, self.column, self.pos as u32, self.pos as u32);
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
        let toks = lex("42");
        assert_eq!(toks[0].kind, TokenKind::LiteralInt);
        assert_eq!(toks[0].value, "42");
    }

    #[test]
    fn float_literal() {
        let toks = lex("3.14");
        assert_eq!(toks[0].kind, TokenKind::LiteralFloat);
    }

    #[test]
    fn string_literal() {
        let toks = lex("\"hello\"");
        assert_eq!(toks[0].kind, TokenKind::LiteralString);
        assert_eq!(toks[0].value, "hello");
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
        assert_eq!(ks, vec![TokenKind::StaticReference, TokenKind::AssignLabel, TokenKind::Eof]);
    }

    #[test]
    fn arrow_and_logical_eq() {
        let ks = kinds("=> ==");
        assert_eq!(ks, vec![TokenKind::Arrow, TokenKind::LogicalEquals, TokenKind::Eof]);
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

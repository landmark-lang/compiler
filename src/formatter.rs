//! Format whitespace around the compiler's tokens. Literal values are decoded
//! by the lexer, so always emit the original source slices, including escapes.
//! Comments live in the gaps between tokens. A final lexical comparison keeps
//! a whitespace change from turning two operators into one or a comment.
use crate::{
    lexer::{delimiter_pairs, Lexer},
    model::token::{end, start, Token, TokenKind as K},
};

/// Default indentation for the command-line formatter.
pub const INDENT: &str = "    ";

/// Reformat one source without resolving imports or running compiler stages.
/// Callers provide an indentation unit so editor preferences and command-line
/// formatting use the same layout and safety checks.
pub fn format_source(src: &str, unit: &str) -> Result<String, String> {
    let mut lexer = Lexer::new(src, "");
    let tokens = lexer.tokenize();
    if let Some(d) = lexer.diagnostics.first() {
        return Err(match &d.primary_span {
            Some(span) => format!("{}:{}: {}", span.line, span.column, d.message),
            None => d.message.clone(),
        });
    }
    let mut error = None;
    let (pairs, depth) = delimiter_pairs(&tokens, |i, msg| {
        let span = &tokens[i].span;
        error.get_or_insert_with(|| format!("{}:{}: {msg}", span.line, span.column));
    });
    if let Some(error) = error {
        return Err(error);
    }
    if depth > 96 {
        return Err("delimiter nesting exceeds the formatter limit of 96".into());
    }
    let out = layout(src, unit, &tokens, &pairs).ok_or("cannot preserve source text")?;
    let mut check = Lexer::new(&out, "");
    let after = check.tokenize();
    if !check.diagnostics.is_empty()
        || tokens.len() != after.len()
        || tokens.iter().zip(&after).any(|(a, b)| {
            a.kind != b.kind || src.get(start(a)..end(a)) != out.get(start(b)..end(b))
        })
    {
        return Err("formatting would change the token stream".into());
    }
    Ok(out)
}

struct Writer<'a> {
    out: String,
    unit: &'a str,
    newline: &'a str,
    depth: usize,
    pending: usize,
}

impl Writer<'_> {
    fn write(&mut self, raw: &str, space: bool) {
        if self.pending > 0 && !self.out.is_empty() {
            for _ in 0..self.pending {
                self.out.push_str(self.newline);
            }
            for _ in 0..self.depth {
                self.out.push_str(self.unit);
            }
        } else if space && !self.out.is_empty() {
            self.out.push(' ');
        }
        self.pending = 0;
        self.out.push_str(raw);
    }

    /// Keep trailing comments attached to their statement. A line comment
    /// always forces a break, even when an enclosing list would fit inline.
    fn trivia(&mut self, mut gap: &str) -> Option<bool> {
        let mut comment = false;
        loop {
            let rest = gap.trim_start();
            let lines = gap[..gap.len() - rest.len()].matches('\n').count();
            if lines >= 2 && self.pending > 0 {
                self.pending = 2;
            }
            if rest.is_empty() {
                if comment && lines > 0 {
                    self.pending = self.pending.max(1);
                }
                return Some(comment);
            }
            let line = rest.starts_with("//");
            let len = if line {
                rest.find(['\r', '\n']).unwrap_or(rest.len())
            } else if rest.starts_with("/*") {
                let mut depth = 1;
                let mut n = 2;
                let bytes = rest.as_bytes();
                while depth > 0 {
                    match bytes.get(n..n + 2)? {
                        b"/*" => {
                            depth += 1;
                            n += 2;
                        }
                        b"*/" => {
                            depth -= 1;
                            n += 2;
                        }
                        _ => n += 1,
                    }
                }
                n
            } else {
                return None;
            };
            let after = self.pending;
            self.pending = if lines == 0 {
                0
            } else {
                after.max(lines.min(2))
            };
            self.write(&rest[..len], true);
            self.pending = if lines > 0 {
                1
            } else if line {
                after.max(1)
            } else {
                after
            };
            comment = true;
            gap = &rest[len..];
        }
    }
}

fn tight_left(k: K) -> bool {
    matches!(
        k,
        K::DotClass
            | K::StaticReference
            | K::Colon
            | K::Comma
            | K::Semicolon
            | K::RParen
            | K::RBracket
    )
}

fn operand(k: K) -> bool {
    matches!(
        k,
        K::Identifier
            | K::This
            | K::Self_
            | K::RBracket
            | K::RParen
            | K::RBrace
            | K::TupleItem
            | K::LiteralBoolean
            | K::LiteralInt
            | K::LiteralFloat
            | K::LiteralString
            | K::LiteralCharacter
            | K::LiteralContext
    )
}

fn space(prev: K, k: K, unary: bool) -> bool {
    if tight_left(k)
        || unary
        || matches!(
            prev,
            K::DotClass | K::StaticReference | K::Annotation | K::LParen | K::LBracket | K::Not
        )
    {
        return false;
    }
    if matches!(k, K::LParen | K::LBracket) {
        return !operand(prev)
            && !matches!(
                prev,
                K::Function | K::Tuple | K::TypeOf | K::Typename | K::SizeOf | K::Comptime
            );
    }
    true
}

fn layout(src: &str, unit: &str, tokens: &[Token], pairs: &[Option<usize>]) -> Option<String> {
    let newline = if src.contains("\r\n") { "\r\n" } else { "\n" };
    let mut w = Writer {
        out: String::new(),
        unit,
        newline,
        depth: 0,
        pending: 0,
    };
    let kind = |i: usize| tokens.get(i).map_or(K::Eof, |t| t.kind);
    let mut prev = K::Eof;
    let mut unary = false;
    let mut last = 0;
    let mut groups = vec![];
    let mut attribute_end = None;
    // At the top of asm(...) both ':' and '::' divide operand lists.
    // Static references within a Landmark operand keep their usual spacing.
    let mut asm_depth = None;
    let mut block_end = false;
    for (i, t) in tokens.iter().enumerate() {
        let k = t.kind;
        let next = kind(i + 1);
        let gap = src.get(last..start(t))?;
        // Decide separation before consuming trivia so a doc comment
        // stays with the following declaration, including after a block.
        if block_end && !tight_left(k) && k != K::Else && k != K::Eof {
            w.pending = if w.depth == 0 { 2 } else { 1 };
        }
        block_end = false;
        let comment = w.trivia(gap)?;
        if k == K::Eof {
            break;
        }
        let raw = src.get(start(t)..end(t))?;
        let closing = matches!(k, K::RBrace | K::RParen | K::RBracket);
        if closing {
            let expanded = groups.pop()?;
            if expanded {
                w.depth -= 1;
                w.pending = 1;
            }
            block_end = k == K::RBrace && (expanded || prev == K::LBrace);
        }
        if k == K::Annotation {
            attribute_end = if kind(i + 2) == K::LParen {
                pairs[i + 2]
            } else {
                Some(i + 1)
            };
        }
        if k == K::LParen
            && i > 0
            && (tokens[i - 1].value == "asm"
                || (i > 1 && tokens[i - 2].value == "asm" && tokens[i - 1].value == "volatile"))
        {
            asm_depth = Some(groups.len() + 1);
        }
        if asm_depth.is_some_and(|d| closing && groups.len() < d) {
            asm_depth = None;
        }
        let separator = asm_depth == Some(groups.len())
            && !(prev == K::StaticReference && k == K::Colon)
            && (matches!(k, K::Colon | K::StaticReference)
                || (prev == K::StaticReference && k != K::RParen));
        let empty = prev == K::LBrace && k == K::RBrace && !comment;
        w.write(
            raw,
            !empty && (separator || space(prev, k, unary) || (comment && !tight_left(k))),
        );
        if matches!(k, K::LBrace | K::LParen | K::LBracket) {
            let close = pairs[i]?;
            let group = src.get(start(t)..end(&tokens[close]))?;
            let record = k == K::LBrace && next == K::Identifier && kind(i + 2) == K::Colon;
            // Blocks and match arms use a line per statement. Keep short
            // records inline and break long argument lists at their commas.
            // Measure normalized tokens so a compact list does not change
            // layout a second time after spaces have been added. Ignore
            // commas and line breaks inside nested calls or closures.
            let mut child = i + 1;
            let mut has_comma = false;
            while child < close {
                has_comma |= kind(child) == K::Comma;
                child = pairs[child].filter(|&p| p > child).unwrap_or(child) + 1;
            }
            let width: usize = tokens[i..=close]
                .iter()
                .map(|t| end(t) - start(t) + 1)
                .sum();
            let multiline = src.get(end(t)..start(&tokens[i + 1]))?.contains('\n');
            let expanded = if k == K::LBrace {
                (close != i + 1 || !group[1..group.len() - 1].trim().is_empty())
                    && (!record || multiline || width > 80)
            } else {
                has_comma && (multiline || width + w.depth * unit.len() > 100)
            };
            groups.push(expanded);
            if expanded {
                w.depth += 1;
                w.pending = 1;
            }
        } else if k == K::Semicolon
            || (k == K::Comma && groups.last() == Some(&true))
            || attribute_end == Some(i)
        {
            w.pending = 1;
            if attribute_end == Some(i) {
                attribute_end = None;
            }
        }
        unary = k == K::Minus && !operand(prev);
        prev = k;
        last = end(t);
    }
    if !w.out.is_empty() {
        w.out.push_str(newline);
    }
    Some(w.out)
}

#[cfg(test)]
mod tests {
    use super::*;
    fn formatted(source: &str) -> String {
        let output = format_source(source, "    ").unwrap();
        assert_eq!(format_source(&output, "    ").unwrap(), output);
        output
    }

    #[test]
    fn rust_style_blocks_types_calls_and_attributes() {
        let code = r#"#operator("+") public fn add(mut this,n:int):int{if n<0{return -n;}else{this.a.b(n,2);return n+1;}}"#;
        assert_eq!(
            formatted(code),
            r#"#operator("+")
public fn add(mut this, n: int): int {
    if n < 0 {
        return -n;
    } else {
        this.a.b(n, 2);
        return n + 1;
    }
}
"#
        );
    }

    #[test]
    fn assembly_constraints_and_static_calls() {
        let value = formatted(
            r#"unsafe fn f(){asm volatile("add %0, %1": [v]"=r"(out):"r"(Type::value()):"cc");asm("":::"memory");}"#,
        );
        assert!(
            value.contains(
                r#"asm volatile("add %0, %1" : [v] "=r"(out) : "r"(Type::value()) : "cc");"#
            ),
            "{value}"
        );
        assert!(value.contains(r#"asm("" ::: "memory");"#));
    }

    #[test]
    fn preserve_literals_comments_and_broken_edits() {
        let code = "fn f(){// hello\r\nlet x=\"🌊//{}\"; /* a /* b */ c */\r\nlet y=`a\r\nb`;}\r\n";
        let value = formatted(code);
        for raw in [
            "// hello\r\n",
            "\"🌊//{}\"",
            "/* a /* b */ c */",
            "`a\r\nb`",
        ] {
            assert!(value.contains(raw), "{value}");
        }
        assert!(format_source("fn unfinished({", "    ").is_err());
    }

    #[test]
    fn comments_stay_with_their_declaration() {
        let src = "fn first() {} // trailing\n// docs\nfn second() {}";
        assert_eq!(
            formatted(src),
            "fn first() {} // trailing\n\n// docs\nfn second() {}\n"
        );
    }
}

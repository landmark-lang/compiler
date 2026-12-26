use crate::model::span::SourceSpan;

/// The domain / category this diagnostic belongs to.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum DiagnosticDomain {
    Lexical,
    Syntax,
    Resolution,
    Type,
    Module,
    Build,
    Internal,
}

/// Severity level of the diagnostic.
#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord)]
pub enum DiagnosticSeverity {
    Error,
    Warning,
    Note,
}

/// A structured compiler diagnostic.  The Rust frontend never calls
/// `process::exit` directly; instead it accumulates `Diagnostic` values and
/// lets the orchestrating layer decide what to do.
#[derive(Debug, Clone)]
pub struct Diagnostic {
    pub severity: DiagnosticSeverity,
    pub domain: DiagnosticDomain,
    pub code: &'static str,
    pub message: String,
    pub primary_span: Option<SourceSpan>,
    /// Optional secondary context spans (e.g. the import chain for module
    /// errors, or the declaration site for a duplicate-use diagnostic).
    pub secondary_spans: Vec<SourceSpan>,
}

impl Diagnostic {
    pub fn error(
        code: &'static str,
        domain: DiagnosticDomain,
        message: impl Into<String>,
        span: impl Into<Option<SourceSpan>>,
    ) -> Self {
        Self {
            severity: DiagnosticSeverity::Error,
            domain,
            code,
            message: message.into(),
            primary_span: span.into(),
            secondary_spans: Vec::new(),
        }
    }

    pub fn warning(
        code: &'static str,
        domain: DiagnosticDomain,
        message: impl Into<String>,
        span: impl Into<Option<SourceSpan>>,
    ) -> Self {
        Self {
            severity: DiagnosticSeverity::Warning,
            domain,
            code,
            message: message.into(),
            primary_span: span.into(),
            secondary_spans: Vec::new(),
        }
    }

    /// Convenience: render the diagnostic as a terminal-formatted string,
    /// mimicking the ANSI output from the Go `console.go` helpers.
    pub fn render(&self) -> String {
        let icon = match self.severity {
            DiagnosticSeverity::Error => "❌",
            DiagnosticSeverity::Warning => "⚠️ ",
            DiagnosticSeverity::Note => "ℹ️ ",
        };
        let color_start = match self.severity {
            DiagnosticSeverity::Error => "\x1b[31m",
            DiagnosticSeverity::Warning => "\x1b[33m",
            DiagnosticSeverity::Note => "\x1b[37m",
        };
        const COLOR_RESET: &str = "\x1b[0m";

        let mut output = if let Some(ref span) = self.primary_span {
            format!(
                "{} {}From: '{}' at {},{}\n{}: {}{}\n",
                icon,
                color_start,
                span.source_path.display(),
                span.line,
                span.column,
                match self.severity {
                    DiagnosticSeverity::Error => "Error",
                    DiagnosticSeverity::Warning => "Warning",
                    DiagnosticSeverity::Note => "Note",
                },
                self.message,
                COLOR_RESET,
            )
        } else {
            format!(
                "{} {}{}: {}{}\n",
                icon,
                color_start,
                match self.severity {
                    DiagnosticSeverity::Error => "Error",
                    DiagnosticSeverity::Warning => "Warning",
                    DiagnosticSeverity::Note => "Note",
                },
                self.message,
                COLOR_RESET,
            )
        };
        if let Some(span) = &self.primary_span {
            output += &format!(
                "  --> {}:{}:{} [{}]\n",
                span.source_path.display(),
                span.line,
                span.column,
                self.code
            );
            output += &excerpt(span);
        }
        for span in self.secondary_spans.iter().rev() {
            output += &format!(
                "  at {}:{}:{}\n",
                span.source_path.display(),
                span.line,
                span.column
            );
        }
        output
    }

    pub fn is_error(&self) -> bool {
        self.severity == DiagnosticSeverity::Error
    }
}

/// A small helper so call-sites can append multiple secondary context spans.
impl Diagnostic {
    pub fn with_secondary(mut self, span: SourceSpan) -> Self {
        self.secondary_spans.push(span);
        self
    }
}

/// A nested lowering error starts with the caller locations, followed by
/// the failing expression. Keep the innermost location primary and report
/// enclosing calls once each. Plain messages need no synthetic location.
pub fn lowering_errors(message: String) -> Vec<Diagnostic> {
    message
        .split('\0')
        .map(|mut text| {
            let mut locations = Vec::new();
            while let Some((prefix, extension, rest)) = [".lmk:", ".landmark:"]
                .into_iter()
                .filter_map(|ext| {
                    text.split_once(ext)
                        .map(|(p, r)| (p, ext.trim_end_matches(':'), r))
                })
                .min_by_key(|(p, _, _)| p.len())
            {
                let Some((line, rest)) = rest.split_once(':') else {
                    break;
                };
                let Some((column, rest)) = rest.split_once(": ") else {
                    break;
                };
                let (Ok(line), Ok(column)) = (line.parse(), column.parse()) else {
                    break;
                };
                if prefix.contains('\n') {
                    break;
                }
                let span = SourceSpan::new(format!("{prefix}{extension}"), line, column, 0, 0);
                if locations.last() != Some(&span) {
                    locations.push(span);
                }
                text = rest;
            }
            let mut d = Diagnostic::error("LOWER", DiagnosticDomain::Type, text, locations.pop());
            d.secondary_spans = locations;
            d
        })
        .collect()
}

/// Lexer columns count bytes. Convert the prefix to display characters
/// without slicing inside a UTF-8 code point. Keep tab stops aligned.
fn excerpt(span: &SourceSpan) -> String {
    let Ok(source) = std::fs::read_to_string(&span.source_path) else {
        return String::new();
    };
    let Some(line) = source.lines().nth(span.line.saturating_sub(1) as usize) else {
        return String::new();
    };
    let prefix = line
        .char_indices()
        .take_while(|(i, _)| *i < span.column.saturating_sub(1) as usize)
        .map(|(_, c)| if c == '\t' { '\t' } else { ' ' })
        .collect::<String>();
    format!("{:>5} | {line}\n      | {prefix}^\n", span.line)
}

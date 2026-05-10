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

        if let Some(ref span) = self.primary_span {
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
        }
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

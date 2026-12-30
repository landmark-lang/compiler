mod assembly;
pub mod attributes;
pub mod base;
pub mod binding_power;
pub mod block;
pub mod class;
#[path = "enum.rs"]
pub mod enum_;
pub mod expr;
pub mod function;
#[path = "impl.rs"]
pub mod impls;
pub mod literals;
pub mod namespace;
pub mod reference;
pub mod statement;
pub mod template;
pub mod types;
pub mod unit;

use std::collections::HashMap;

use crate::ast::{flags, scope, AstKind, NodeId};
use crate::config::{CompilerPaths, Diagnostic, DiagnosticDomain, PackageManifest};
use crate::io::SourceReader;
use crate::model::span::SourceSpan;
use crate::model::token::{Token, TokenKind};

// ── Parse error ───────────────────────────────────────────────────────────────

/// A fatal parse error that aborts the current parse path.  Non-fatal errors
/// are accumulated in `Parser::diagnostics`.
#[derive(Debug, Clone)]
pub struct ParseError {
    pub diagnostic: Diagnostic,
}

impl ParseError {
    fn new(diagnostic: Diagnostic) -> Self {
        Self { diagnostic }
    }
}

pub type ParseResult<T> = Result<T, ParseError>;

// ── Import-job tracking (cycle detection) ─────────────────────────────────────

#[derive(Debug, Clone, Default)]
struct ImportJobs {
    jobs: Vec<Option<String>>,
}

impl ImportJobs {
    fn contains(&self, path: &str) -> bool {
        self.jobs.iter().any(|j| j.as_deref() == Some(path))
    }

    fn create(&mut self, path: String) -> usize {
        let id = self.jobs.len();
        self.jobs.push(Some(path));
        id
    }

    fn remove(&mut self, id: usize) {
        if let Some(slot) = self.jobs.get_mut(id) {
            *slot = None;
        }
    }
}

// ── Parser state ──────────────────────────────────────────────────────────────

/// A source provider owns the entire read policy for an in-memory session.
/// An error never falls back to reading a stale file from disk.
type SourceProvider = Box<dyn Fn(&str) -> Result<String, String> + Send + Sync>;

pub struct Parser {
    source_provider: Option<SourceProvider>,
    // Per-file parser state.
    pub file: String,
    pub current_directory: String,
    pub tokens: Vec<Token>,
    pub cursor: usize,

    // Project-wide state.
    pub root: String,
    pub source_root: String,
    pub std_root: String,
    pub lib_root: String,
    pub manifest: PackageManifest,
    pub full_graph: bool,
    /// Native inputs of packages actually imported by this graph. Record each
    /// package once even when several modules import different entry points.
    pub(crate) c_packages: Vec<(String, crate::config::CInputs)>,
    versions: HashMap<String, String>,

    // Collected namespaces and diagnostics.
    pub namespaces: Vec<NodeId>,
    pub diagnostics: Vec<Diagnostic>,

    // Cycle detection.
    import_jobs: ImportJobs,

    // Count of files skipped because their checksum was unchanged.
    pub skipped_files: usize,
    source_meta: HashMap<String, SourceReader>,
    import_meta: HashMap<String, NodeId>,
}

impl Parser {
    // ── Constructor ───────────────────────────────────────────────────────────

    pub fn new(root: impl Into<String>, manifest: PackageManifest) -> Self {
        let root = root.into();
        Self::new_with_paths(root.clone(), manifest, CompilerPaths::from_root(root))
    }

    pub fn new_with_paths(
        root: impl Into<String>,
        manifest: PackageManifest,
        paths: CompilerPaths,
    ) -> Self {
        let root = root.into();
        let current_directory = root.clone() + "/src";
        let source_root = current_directory.clone();
        Self {
            source_provider: None,
            file: String::new(),
            current_directory,
            tokens: Vec::new(),
            cursor: 0,
            root,
            source_root,
            std_root: paths.std,
            lib_root: paths.lib,
            manifest,
            full_graph: false,
            c_packages: vec![],
            versions: HashMap::new(),
            namespaces: Vec::new(),
            diagnostics: Vec::new(),
            import_jobs: ImportJobs::default(),
            skipped_files: 0,
            source_meta: HashMap::new(),
            import_meta: HashMap::new(),
        }
    }

    /// Resolve every source, including recursive imports, through the supplied
    /// overlay. Editor sessions neither consult nor update the build cache.
    /// Package identities still come from validated installed manifests.
    pub fn use_sources(
        &mut self,
        provider: impl Fn(&str) -> Result<String, String> + Send + Sync + 'static,
    ) {
        self.source_provider = Some(Box::new(provider));
        self.full_graph = true;
    }

    // ── Diagnostic helpers ────────────────────────────────────────────────────

    fn current_span(&self) -> SourceSpan {
        if let Some(tok) = self.tokens.get(self.cursor) {
            tok.span.clone()
        } else {
            SourceSpan::new(&self.file, 0, 0, 0, 0)
        }
    }

    fn last_span(&self) -> SourceSpan {
        if let Some(tok) = self.tokens.last() {
            tok.span.clone()
        } else {
            SourceSpan::new(&self.file, 0, 0, 0, 0)
        }
    }

    pub fn emit_error(&mut self, parse_error: ParseError) {
        self.diagnostics.push(parse_error.diagnostic);
    }

    pub fn error(&self, code: &'static str, message: impl Into<String>) -> ParseError {
        let diag = Diagnostic::error(code, DiagnosticDomain::Syntax, message, self.current_span());
        ParseError::new(diag)
    }

    pub fn error_at(
        &self,
        code: &'static str,
        message: impl Into<String>,
        span: SourceSpan,
    ) -> ParseError {
        let diag = Diagnostic::error(code, DiagnosticDomain::Syntax, message, span);
        ParseError::new(diag)
    }

    pub fn emit_warning(&mut self, code: &'static str, message: impl Into<String>) {
        let span = self.current_span();
        self.diagnostics.push(Diagnostic::warning(
            code,
            DiagnosticDomain::Syntax,
            message,
            span,
        ));
    }

    // ── Token navigation ──────────────────────────────────────────────────────

    /// Return the token at `cursor + ahead` without consuming it.
    /// Returns an EOF token if out of bounds.
    pub fn peek(&self, ahead: usize) -> &Token {
        let idx = self.cursor + ahead;
        if idx < self.tokens.len() {
            &self.tokens[idx]
        } else {
            self.tokens.last().expect("token stream must end with EOF")
        }
    }

    /// Return the current token without consuming it.
    pub fn next(&self) -> &Token {
        self.peek(0)
    }

    /// Consume and return the current token, asserting its kind.
    /// Emits a diagnostic and returns an `Err` if the kind doesn't match.
    pub fn eat(&mut self, expected: TokenKind, message: &str) -> ParseResult<Token> {
        let count = self.tokens.len();
        if self.cursor >= count || self.tokens[self.cursor].kind == TokenKind::Eof {
            let span = self.last_span();
            return Err(self.error_at("PARSE-001", "Unexpected end of file", span));
        }

        let tok = self.tokens[self.cursor].clone();
        if tok.kind != expected {
            let msg = format!("Unexpected token '{}'. Expected {}", tok.value, message);
            return Err(self.error("PARSE-002", msg));
        }
        self.cursor += 1;
        Ok(tok)
    }

    /// Consume the mandatory end-of-statement semicolon.
    pub fn parse_end_of_statement(&mut self) -> ParseResult<()> {
        self.eat(
            TokenKind::Semicolon,
            "a semicolon ';' at the end of this statement",
        )?;
        Ok(())
    }

    pub fn write_checksums(&self) -> Result<(), String> {
        for (path, source) in &self.source_meta {
            if let Some(parent) = std::path::Path::new(path).parent() {
                std::fs::create_dir_all(parent)
                    .map_err(|error| format!("Cannot create checksum directory: {error}"))?;
            }
            std::fs::write(path, source.hashcode.as_bytes())
                .map_err(|error| format!("Cannot write checksum '{}': {error}", path))?;
        }
        Ok(())
    }

    // ── Modifier parser ───────────────────────────────────────────────────────

    /// Consume leading access and flag modifiers, returning `(flags, scope)`.
    ///
    /// Fixes the Go bug where the return values were declared in the wrong
    /// order and then swapped at the call site.
    pub fn eat_modifiers(&mut self, parent_kind: Option<AstKind>) -> ParseResult<(u32, u32)> {
        let mut ast_flags: u32 = 0;
        let mut ast_scope: u32 = 0;

        loop {
            let tok = self.next().clone();
            match tok.kind {
                TokenKind::ScopeNamespace => {
                    self.consume_namespace_modifier(&tok, &mut ast_scope)?
                }
                TokenKind::ScopeClass => {
                    self.consume_class_scope_modifier(parent_kind, &tok, &mut ast_scope)?
                }
                TokenKind::Unsafe
                | TokenKind::Final
                | TokenKind::Comptime
                | TokenKind::External
                | TokenKind::Export => {
                    self.consume_flag_modifier(parent_kind, tok.kind, &mut ast_flags)?
                }
                _ => break,
            }
        }

        if ast_scope & scope::LIBRARY != 0 && ast_flags & flags::EXPORTED != 0 {
            return Err(self.error(
                "PARSE-VISIBILITY",
                "A __library__ declaration cannot be exported.",
            ));
        }
        Ok((ast_flags, ast_scope))
    }

    fn consume_namespace_modifier(
        &mut self,
        tok: &crate::model::token::Token,
        ast_scope: &mut u32,
    ) -> ParseResult<()> {
        if *ast_scope & (scope::INTERNAL | scope::LIBRARY | scope::DECLARED) != 0 {
            return Err(self.error(
                "PARSE-010",
                "Duplicate use of a namespace-level access modifier on one symbol.",
            ));
        }
        *ast_scope |= match tok.value.as_str() {
            "internal" => scope::INTERNAL,
            "__library__" => scope::LIBRARY,
            _ => scope::DECLARED,
        };
        self.cursor += 1;
        Ok(())
    }

    fn consume_class_scope_modifier(
        &mut self,
        parent_kind: Option<AstKind>,
        tok: &crate::model::token::Token,
        ast_scope: &mut u32,
    ) -> ParseResult<()> {
        let is_class_ctx = parent_kind.map_or(false, |k| {
            matches!(
                k,
                AstKind::ClassDeclaration | AstKind::BaseDeclaration | AstKind::EnumDeclaration
            )
        });
        if !is_class_ctx {
            return Err(self.error(
                "PARSE-012",
                "Unexpected use of class-level access modifier outside of a class, base, or enum.",
            ));
        }
        if (*ast_scope & scope::PUBLIC != 0)
            || (*ast_scope & scope::EXCLUSIVE != 0)
            || (*ast_scope & scope::CLASSIFIED != 0)
        {
            return Err(self.error(
                "PARSE-013",
                "Duplicate use of a class-level access modifier on one symbol.",
            ));
        }
        *ast_scope |= match tok.value.as_str() {
            "public" => scope::PUBLIC,
            "exclusive" => scope::EXCLUSIVE,
            _ => scope::CLASSIFIED,
        };
        self.cursor += 1;
        Ok(())
    }

    fn consume_flag_modifier(
        &mut self,
        parent_kind: Option<AstKind>,
        kind: TokenKind,
        ast_flags: &mut u32,
    ) -> ParseResult<()> {
        match kind {
            TokenKind::Unsafe => {
                self.ensure_flag_absent(
                    *ast_flags,
                    flags::UNSAFE,
                    "PARSE-011",
                    "Duplicate use of the 'unsafe' keyword on a single symbol.",
                )?;
                *ast_flags |= flags::UNSAFE;
            }
            TokenKind::Final => {
                self.ensure_flag_absent(
                    *ast_flags,
                    flags::FINAL,
                    "PARSE-017",
                    "Duplicate use of the 'final' keyword on a single symbol.",
                )?;
                *ast_flags |= flags::FINAL;
            }
            TokenKind::Comptime => {
                self.ensure_flag_absent(
                    *ast_flags,
                    flags::COMPTIME,
                    "PARSE-018",
                    "Duplicate use of the 'comptime' keyword on a single symbol.",
                )?;
                *ast_flags |= flags::COMPTIME;
            }
            TokenKind::External => {
                if parent_kind != Some(AstKind::Namespace) {
                    return Err(self.error(
                        "PARSE-014",
                        "Unexpected use of the 'external' keyword outside of a namespace.",
                    ));
                }
                self.ensure_flag_absent(
                    *ast_flags,
                    flags::EXTERNAL,
                    "PARSE-015",
                    "Duplicate use of the 'external' keyword on a single symbol.",
                )?;
                *ast_flags |= flags::EXTERNAL;
            }
            TokenKind::Export => {
                self.ensure_flag_absent(
                    *ast_flags,
                    flags::EXPORTED,
                    "PARSE-016",
                    "Duplicate use of the 'export' keyword on a single symbol.",
                )?;
                *ast_flags |= flags::EXPORTED;
            }
            _ => {}
        }

        self.cursor += 1;
        Ok(())
    }

    fn ensure_flag_absent(
        &mut self,
        ast_flags: u32,
        bit: u32,
        code: &'static str,
        message: &'static str,
    ) -> ParseResult<()> {
        if ast_flags & bit != 0 {
            return Err(self.error(code, message));
        }
        Ok(())
    }

    // ── Import-job management ─────────────────────────────────────────────────

    pub fn has_import_job(&self, path: &str) -> bool {
        self.import_jobs.contains(path)
    }

    pub fn create_import_job(&mut self, path: String) -> usize {
        self.import_jobs.create(path)
    }

    pub fn remove_import_job(&mut self, id: usize) {
        self.import_jobs.remove(id);
    }
}

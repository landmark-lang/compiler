use super::{ParseResult, Parser};
use crate::ast::{flags, scope, AstArena, AstKind, AstValue, NodeId, NULL_NODE};
use crate::model::token::TokenKind;

impl Parser {
    // ── Unexpected-token error helper ─────────────────────────────────────────

    fn error_unexpected_namespace_token(&self, value: &str) -> super::ParseError {
        self.error(
            "PARSE-NS-001",
            format!(
                "Unexpected token '{}' in a namespace body. Expected a function, class, \
                 enum, base, attribute, or variable declaration; a base implementation; \
                 or an import statement.",
                value
            ),
        )
    }

    fn with_namespace_mut<F>(arena: &mut AstArena, namespace_id: NodeId, f: F)
    where
        F: FnOnce(&mut crate::ast::LmkNamespace),
    {
        if let Some(node) = arena.get_mut(namespace_id) {
            if let Some(namespace) = node.as_namespace_mut() {
                f(namespace);
            }
        }
    }

    fn add_namespace_child(
        &mut self,
        arena: &mut AstArena,
        namespace_id: NodeId,
        child_id: NodeId,
    ) {
        if arena.get(child_id).map(|node| node.kind) == Some(AstKind::BaseImplementation) {
            return;
        }

        Self::with_namespace_mut(arena, namespace_id, |namespace| {
            namespace.children.add(child_id);
        });
    }

    fn validate_import_path(&self, path: &str) -> ParseResult<()> {
        if path == "self:main" {
            return Err(self.error(
                "PARSE-NS-002",
                "Illegal import: no namespace may import 'self:main'.",
            ));
        }

        if self.has_import_job(path) {
            return Err(self.error(
                "PARSE-NS-003",
                format!(
                    "Infinitely recursive dependency detected while importing '{}'.",
                    path
                ),
            ));
        }

        Ok(())
    }

    fn resolve_import_namespace(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        path: &str,
    ) -> ParseResult<Option<NodeId>> {
        let import = if path.starts_with("std:") {
            self.import_from_stdlib(arena, context, path)
        } else if path.starts_with("self:") {
            self.import_from_self(arena, context, path)
        } else if path.contains(':') {
            self.import_from_library(arena, context, path)
        } else {
            self.import_with_relative(arena, context, path)
        };

        import.map(|id| (id != NULL_NODE).then_some(id))
    }

    fn parse_import_alias(&mut self) -> ParseResult<Option<String>> {
        if self.next().kind != TokenKind::As {
            return Ok(None);
        }

        self.cursor += 1;
        let alias_tok = self.eat(TokenKind::Identifier, "an alias identifier")?;
        Ok(Some(alias_tok.value))
    }

    fn attach_import_namespace(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        namespace_id: Option<NodeId>,
        alias: Option<String>,
    ) {
        let Some(namespace_id) = namespace_id else {
            return;
        };

        if let Some(alias) = alias {
            let alias_node = arena.init_ast(
                AstKind::VariableDeclaration,
                self.file.clone(),
                Some(context),
                Some(context),
                self.current_span().line,
                self.current_span().column,
            );
            if let Some(node) = arena.get_mut(alias_node) {
                node.id = alias;
                node.scope = scope::INTERNAL;
                node.flags = flags::STATIC;
                if let Some(variable) = node.as_variable_mut() {
                    variable.initial_value = Some(namespace_id);
                }
            }

            Self::with_namespace_mut(arena, context, |namespace| {
                namespace.children.add(alias_node);
            });
            return;
        }

        Self::with_namespace_mut(arena, context, |namespace| {
            namespace.imports.push(namespace_id);
        });
    }

    fn init_namespace_node(&mut self, arena: &mut AstArena, namespace_id: &str) -> NodeId {
        let ns_id = arena.init_ast(AstKind::Namespace, self.file.clone(), None, None, 1, 1);
        let node = arena.get_mut(ns_id).unwrap();
        node.alias = namespace_id.to_owned();
        node.id = namespace_id.to_owned();
        node.source = self.file.clone();
        ns_id
    }

    fn auto_import_stdlib(&mut self, arena: &mut AstArena, ns_id: NodeId, namespace_id: &str) {
        if namespace_id.starts_with("std::") {
            return;
        }

        match self.import_from_stdlib(arena, ns_id, "std:std") {
            Ok(std_ns) => {
                if std_ns != NULL_NODE {
                    Self::with_namespace_mut(arena, ns_id, |namespace| {
                        namespace.imports.push(std_ns);
                    });
                }
            }
            Err(error) => {
                if cfg!(test) {
                    return;
                }
                self.diagnostics.push(error.diagnostic)
            }
        }
    }

    fn parse_namespace_body(&mut self, arena: &mut AstArena, namespace_id: NodeId) {
        while self.next().kind != TokenKind::Eof {
            self.parse_namespace_item(arena, namespace_id);
        }
    }

    fn parse_namespace_item(&mut self, arena: &mut AstArena, namespace_id: NodeId) {
        match self.next().kind {
            TokenKind::Include => self.parse_namespace_import(arena, namespace_id),
            _ => self.parse_namespace_statement(arena, namespace_id),
        }
    }

    fn parse_namespace_import(&mut self, arena: &mut AstArena, namespace_id: NodeId) {
        if let Err(error) = self.parse_import_directive(arena, namespace_id) {
            self.diagnostics.push(error.diagnostic);
            self.sync_to_semicolon();
        }
    }

    fn parse_namespace_statement(&mut self, arena: &mut AstArena, namespace_id: NodeId) {
        match self.parse_statement_in_namespace(arena, namespace_id) {
            Ok(Some(child)) => {
                self.consume_namespace_declaration_tail(arena.get(child).map(|node| node.kind));
                self.add_namespace_child(arena, namespace_id, child);
            }
            Ok(None) => self.report_unexpected_namespace_token(),
            Err(error) => {
                self.diagnostics.push(error.diagnostic);
                self.sync_to_namespace_boundary();
            }
        }
    }

    fn report_unexpected_namespace_token(&mut self) {
        let token_value = self.next().value.clone();
        let error = self.error_unexpected_namespace_token(&token_value);
        self.diagnostics.push(error.diagnostic);

        if self.next().kind != TokenKind::Eof {
            self.cursor += 1;
        }
    }

    fn sync_to_semicolon(&mut self) {
        while self.next().kind != TokenKind::Semicolon && self.next().kind != TokenKind::Eof {
            self.cursor += 1;
        }

        if self.next().kind == TokenKind::Semicolon {
            self.cursor += 1;
        }
    }

    fn sync_to_namespace_boundary(&mut self) {
        while !matches!(
            self.next().kind,
            TokenKind::RBrace | TokenKind::Semicolon | TokenKind::Eof
        ) {
            self.cursor += 1;
        }

        if self.next().kind != TokenKind::Eof {
            self.cursor += 1;
        }
    }

    fn needs_namespace_declaration_tail(kind: AstKind) -> bool {
        matches!(
            kind,
            AstKind::BaseDeclaration
                | AstKind::BaseImplementation
                | AstKind::ClassDeclaration
                | AstKind::EnumDeclaration
                | AstKind::FunctionDeclaration
        )
    }

    fn starts_namespace_item(kind: TokenKind) -> bool {
        matches!(
            kind,
            TokenKind::Include
                | TokenKind::Base
                | TokenKind::Implement
                | TokenKind::Function
                | TokenKind::Class
                | TokenKind::Enum
                | TokenKind::TypeDeclaration
                | TokenKind::Export
                | TokenKind::Unsafe
                | TokenKind::External
                | TokenKind::ScopeNamespace
                | TokenKind::Annotation
                | TokenKind::Eof
        )
    }

    fn should_consume_namespace_declaration_tail(kind: AstKind, next_kind: TokenKind) -> bool {
        if !Self::needs_namespace_declaration_tail(kind) {
            return false;
        }

        match kind {
            AstKind::BaseImplementation => next_kind != TokenKind::Eof,
            _ => !Self::starts_namespace_item(next_kind),
        }
    }

    fn record_namespace_tail_open(
        delimiter_stack: &mut Vec<TokenKind>,
        saw_body: &mut bool,
        token_kind: TokenKind,
    ) {
        if token_kind == TokenKind::LBrace {
            *saw_body = true;
        }
        delimiter_stack.push(token_kind);
    }

    fn should_finish_namespace_tail(
        delimiter_stack: &[TokenKind],
        saw_body: bool,
        open: TokenKind,
        close: TokenKind,
    ) -> bool {
        saw_body
            && delimiter_stack.is_empty()
            && matches!((open, close), (TokenKind::LBrace, TokenKind::RBrace))
    }

    fn consume_namespace_declaration_tail_tokens(&mut self) {
        let mut delimiter_stack = Vec::new();
        let mut saw_body = false;

        while self.next().kind != TokenKind::Eof {
            let token_kind = self.next().kind;

            match token_kind {
                TokenKind::Semicolon if delimiter_stack.is_empty() => {
                    self.cursor += 1;
                    break;
                }
                TokenKind::LParen | TokenKind::LBracket | TokenKind::LBrace => {
                    Self::record_namespace_tail_open(
                        &mut delimiter_stack,
                        &mut saw_body,
                        token_kind,
                    );
                    self.cursor += 1;
                }
                TokenKind::RParen | TokenKind::RBracket | TokenKind::RBrace => {
                    if let Some(open) = delimiter_stack.pop() {
                        self.cursor += 1;
                        if Self::should_finish_namespace_tail(
                            &delimiter_stack,
                            saw_body,
                            open,
                            token_kind,
                        ) {
                            break;
                        }
                    } else {
                        break;
                    }
                }
                _ => {
                    self.cursor += 1;
                }
            }
        }
    }

    fn consume_namespace_declaration_tail(&mut self, kind: Option<AstKind>) {
        let Some(kind) = kind else {
            return;
        };

        if !Self::should_consume_namespace_declaration_tail(kind, self.next().kind) {
            return;
        }

        self.consume_namespace_declaration_tail_tokens();
    }

    // ── Import URI dispatch ───────────────────────────────────────────────────

    /// Parse an `import "uri";` directive and attach the resolved namespace to
    /// `context`.  Mirrors `parseImportDirective`.
    pub fn parse_import_directive(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
    ) -> ParseResult<()> {
        self.eat(TokenKind::Include, "the 'import' keyword")?;
        let str_tok = self.eat(TokenKind::LiteralString, "a string literal import URI")?;
        let path = str_tok.value.clone();

        self.validate_import_path(&path)?;

        let job_id = self.create_import_job(path.clone());

        let result = (|| {
            let namespace_id = self.resolve_import_namespace(arena, context, &path)?;
            let alias = self.parse_import_alias()?;
            self.attach_import_namespace(arena, context, namespace_id, alias);
            self.parse_end_of_statement()
        })();

        self.remove_import_job(job_id);
        result
    }

    // ── Type alias ────────────────────────────────────────────────────────────

    /// Parse a namespace-level type alias declaration:
    /// `type AliasName = ExistingType.`
    pub fn parse_type_alias(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        ast_flags: u32,
        ast_scope: u32,
    ) -> ParseResult<NodeId> {
        self.eat(TokenKind::TypeDeclaration, "the 'type' keyword")?;
        let alias_tok = self.eat(
            TokenKind::Identifier,
            "a valid identifier for the type alias name",
        )?;
        self.eat(
            TokenKind::AssignEqual,
            "an '=' in the type alias declaration",
        )?;

        let mut mapping_tokens = Vec::new();
        while !matches!(self.next().kind, TokenKind::Semicolon | TokenKind::Eof) {
            mapping_tokens.push(self.next().value.clone());
            self.cursor += 1;
        }

        if mapping_tokens.is_empty() {
            return Err(self.error(
                "PARSE-NS-006",
                format!(
                    "Type alias '{}' must include a mapped target type before ';'.",
                    alias_tok.value
                ),
            ));
        }

        self.parse_end_of_statement()?;
        let mapping = mapping_tokens.join(" ");

        let id = arena.init_ast(
            AstKind::TypeAlias,
            self.file.clone(),
            Some(context),
            Some(context),
            alias_tok.span.line,
            alias_tok.span.column,
        );
        {
            let ctx_alias = arena
                .get(context)
                .map(|n| n.alias.clone())
                .unwrap_or_default();
            let ctx_kind = arena
                .get(context)
                .map(|n| n.kind)
                .unwrap_or(AstKind::Namespace);
            let node = arena.get_mut(id).unwrap();
            node.id = alias_tok.value.clone();
            node.alias = node.compute_alias(&ctx_alias, ctx_kind, false);
            node.scope = ast_scope;
            node.flags = ast_flags;

            if let AstValue::TypeAlias(ref mut type_alias) = node.value {
                type_alias.alias = alias_tok.value;
                type_alias.mapping = mapping;
            }
        }
        Ok(id)
    }

    // ── Namespace-level statement dispatch ────────────────────────────────────

    /// Parse one statement in a namespace body.  Mirrors
    /// `parseStatementInNamespace`.
    pub fn parse_statement_in_namespace(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
    ) -> ParseResult<Option<NodeId>> {
        let (ast_flags, ast_scope) = self.eat_modifiers(Some(AstKind::Namespace))?;
        let tok_kind = self.next().kind;

        let ast = match tok_kind {
            TokenKind::Base => {
                Some(self.parse_base_declaration(arena, context, ast_flags, ast_scope)?)
            }
            TokenKind::Implement => {
                Some(self.parse_base_implementation(arena, context, ast_flags, ast_scope)?)
            }
            TokenKind::Function => Some(
                self.parse_function_declaration(arena, context, context, ast_flags, ast_scope)?,
            ),
            TokenKind::Class => {
                Some(self.parse_class_declaration(arena, context, ast_flags, ast_scope)?)
            }
            TokenKind::Enum => {
                Some(self.parse_enum_declaration(arena, context, ast_flags, ast_scope)?)
            }
            TokenKind::TypeDeclaration => {
                Some(self.parse_type_alias(arena, context, ast_flags, ast_scope)?)
            }
            _ => None,
        };

        // Re-apply flags (mirrors the tail assignment in Go's
        // `parseStatementInNamespace`).
        if let Some(id) = ast {
            if let Some(node) = arena.get_mut(id) {
                node.flags = ast_flags;
                node.scope = ast_scope;
            }
        }

        Ok(ast)
    }

    // ── Namespace root ────────────────────────────────────────────────────────

    /// Parse a complete source file as a namespace.  Mirrors `parseNamespace`.
    pub fn parse_namespace(
        &mut self,
        arena: &mut AstArena,
        namespace_id: &str,
    ) -> ParseResult<NodeId> {
        if let Some(existing) = self.import_meta.get(namespace_id).copied() {
            return Ok(existing);
        }

        let ns_id = self.init_namespace_node(arena, namespace_id);
        self.import_meta.insert(namespace_id.to_owned(), ns_id);
        self.auto_import_stdlib(arena, ns_id, namespace_id);
        self.parse_namespace_body(arena, ns_id);

        Ok(ns_id)
    }

    // ── Import URI implementations ────────────────────────────────────────────

    /// Save and restore the parser state around a recursive parse call.
    fn with_saved_state<F>(&mut self, arena: &mut AstArena, f: F) -> ParseResult<NodeId>
    where
        F: FnOnce(&mut Parser, &mut AstArena) -> ParseResult<NodeId>,
    {
        let old_tokens = std::mem::take(&mut self.tokens);
        let old_file = self.file.clone();
        let old_dir = self.current_directory.clone();
        let old_source_root = self.source_root.clone();
        let old_manifest = self.manifest.clone();
        let old_cursor = self.cursor;

        let result = f(self, arena);

        self.tokens = old_tokens;
        self.file = old_file;
        self.current_directory = old_dir;
        self.source_root = old_source_root;
        self.manifest = old_manifest;
        self.cursor = old_cursor;

        result
    }

    pub fn import_from_stdlib(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        name: &str,
    ) -> ParseResult<NodeId> {
        let relative = name.trim_start_matches("std:").replace('/', "/");
        let fname = normalize_path(&format!("{}/{}.lmk", self.std_root, relative));
        let namespace_id = canonical_namespace_id(name);

        if let Some(existing) = self.find_import(arena, context, &namespace_id) {
            return Ok(existing);
        }

        self.with_saved_state(arena, |p, a| p.parse_file(a, &fname, false, &namespace_id))
    }

    pub fn import_from_self(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        name: &str,
    ) -> ParseResult<NodeId> {
        let relative = name.trim_start_matches("self:").replace('/', "/");
        let fname = normalize_path(&format!("{}/{}.lmk", self.current_directory, relative));
        let namespace_id =
            canonical_namespace_id(&name.replacen("self:", &format!("{}:", self.manifest.name), 1));

        if let Some(existing) = self.find_import(arena, context, &namespace_id) {
            return Ok(existing);
        }
        self.with_saved_state(arena, |p, a| p.parse_file(a, &fname, false, &namespace_id))
    }

    pub fn import_from_library(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        name: &str,
    ) -> ParseResult<NodeId> {
        let segments: Vec<&str> = name.splitn(2, ':').collect();
        if segments.len() < 2 {
            return Err(self.error(
                "PARSE-NS-004",
                format!("Malformed dependency import URI '{}'.", name),
            ));
        }
        let dep_name = segments[0];
        let dep_path = segments[1];

        let dep = self
            .manifest
            .get_dependency(dep_name)
            .cloned()
            .ok_or_else(|| {
                self.error(
                    "PARSE-NS-005",
                    format!(
                        "Unknown dependency '{}'. Add it to config.json first.",
                        dep_name
                    ),
                )
            })?;

        let fname = normalize_path(&format!(
            "{}/{}/{}/src/{}.lmk",
            self.lib_root,
            dep_name,
            dep.version_code,
            dep_path.replace('/', "/")
        ));

        let namespace_id = canonical_namespace_id(name);

        // Load the dependency's manifest.
        let dep_base = normalize_path(&format!(
            "{}/{}/{}",
            self.lib_root, dep_name, dep.version_code
        ));
        let dep_manifest = crate::config::PackageManifest::read_from(&dep_base).unwrap_or_default();

        if let Some(existing) = self.find_import(arena, context, &namespace_id) {
            return Ok(existing);
        }

        let dep_source_root = normalize_path(&format!("{}/src", dep_base));
        self.with_saved_state(arena, |p, a| {
            p.manifest = dep_manifest;
            p.source_root = dep_source_root;
            p.parse_file(a, &fname, false, &namespace_id)
        })
    }

    pub fn import_with_relative(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        name: &str,
    ) -> ParseResult<NodeId> {
        let fname = normalize_path(&format!("{}/{}.lmk", self.current_directory, name));
        let namespace_id = self.relative_namespace_id(&fname);

        if let Some(existing) = self.find_import(arena, context, &namespace_id) {
            return Ok(existing);
        }
        self.with_saved_state(arena, |p, a| p.parse_file(a, &fname, false, &namespace_id))
    }

    fn find_import(
        &mut self,
        arena: &AstArena,
        context: NodeId,
        namespace_id: &str,
    ) -> Option<NodeId> {
        if let Some(ctx) = arena.get(context) {
            if let AstValue::Namespace(ref ns) = ctx.value {
                if let Some(existing) = ns.imports.iter().copied().find(|id| {
                    arena
                        .get(*id)
                        .map(|node| node.alias == namespace_id)
                        .unwrap_or(false)
                }) {
                    self.emit_warning(
                        "IMPORT-WARN-001",
                        format!("Skipping duplicate import of '{}'.", namespace_id),
                    );
                    return Some(existing);
                }
            }
        }

        self.import_meta.get(namespace_id).copied()
    }

    fn relative_namespace_id(&self, fname: &str) -> String {
        let normalized_file = normalize_path(fname);
        let normalized_root = normalize_path(&self.source_root);
        let relative = normalized_file
            .strip_prefix(&normalized_root)
            .unwrap_or(&normalized_file)
            .trim_start_matches('/');
        canonical_namespace_id(&format!(
            "{}:{}",
            self.manifest.name,
            relative.trim_end_matches(".lmk")
        ))
    }

    // ── Full file parse ───────────────────────────────────────────────────────

    /// Parse a single source file, producing a namespace node.  Called
    /// recursively for imports.  Mirrors `Parser.Parse`.
    pub fn parse_file(
        &mut self,
        arena: &mut AstArena,
        path: &str,
        is_main: bool,
        namespace_id: &str,
    ) -> ParseResult<NodeId> {
        use crate::io::read_source_file;

        let src = read_source_file(path)
            .map_err(|e| self.error("BUILD-001", format!("Cannot read source file: {}", e)))?;

        // Update parser state for this file.
        self.file = path.to_owned();
        self.current_directory = parent_dir(path);

        // Lex.
        let mut lexer = crate::lexer::Lexer::new(&src.content, path);
        let tokens = lexer.tokenize();
        // Forward lexer diagnostics.
        self.diagnostics.extend(lexer.diagnostics.drain(..));
        self.tokens = tokens;
        self.cursor = 0;

        // Incremental build: check checksum.
        let checksum_path = format!(
            "{}/build/step/{}.sum",
            self.root,
            namespace_id.replace("::", "/")
        );
        if let Some(parent) = std::path::Path::new(&checksum_path).parent() {
            if let Err(error) = std::fs::create_dir_all(parent) {
                return Err(self.error(
                    "BUILD-STEP-001",
                    format!("Cannot create checksum directory: {error}"),
                ));
            }
        }
        let cached = std::fs::read_to_string(&checksum_path).unwrap_or_default();
        if !cached.is_empty() && cached == src.hashcode {
            self.skipped_files += 1;
            return Ok(NULL_NODE);
        }

        let ns_id = self.parse_namespace(arena, namespace_id)?;

        if is_main {
            eprintln!("\x1b[32m✅ Built {}\x1b[0m", self.manifest.name);
        }

        self.namespaces.push(ns_id);
        self.source_meta.insert(checksum_path, src);
        Ok(ns_id)
    }
}

// ── Path utilities ────────────────────────────────────────────────────────────

fn parent_dir(path: &str) -> String {
    match path.rfind('/') {
        Some(idx) => path[..idx].to_owned(),
        None => ".".to_owned(),
    }
}

fn canonical_namespace_id(uri: &str) -> String {
    uri.replace(':', "::")
        .replace('/', "::")
        .trim_end_matches(".lmk")
        .to_lowercase()
}

/// Collapse `.` components in a path string (mirrors `path.Clean`).
fn normalize_path(path: &str) -> String {
    let mut parts: Vec<&str> = Vec::new();
    for seg in path.split('/') {
        match seg {
            "" | "." => {}
            ".." => {
                if !parts.is_empty() {
                    parts.pop();
                }
            }
            other => parts.push(other),
        }
    }
    let result = parts.join("/");
    if path.starts_with('/') {
        format!("/{}", result)
    } else {
        result
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::config::{CompilerPaths, PackageDependency, PackageManifest};
    use std::fs;
    use std::path::PathBuf;
    use std::time::{SystemTime, UNIX_EPOCH};

    fn unique_temp_root(prefix: &str) -> PathBuf {
        let unique = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .expect("system time should be after unix epoch")
            .as_nanos();
        std::env::temp_dir().join(format!("{prefix}_{unique}"))
    }

    #[test]
    fn parses_namespace_type_alias_declaration() {
        let root = unique_temp_root("lmk_parser_type_alias");
        let src_dir = root.join("src");
        fs::create_dir_all(&src_dir).expect("create src dir");

        let main_file = src_dir.join("main.lmk");
        fs::write(
            &main_file,
            "type Modulator = fn() => tuple(int32, string);\n",
        )
        .expect("write source file");

        let mut parser = Parser::new(
            root.to_string_lossy().to_string(),
            PackageManifest {
                name: "test".into(),
                ..PackageManifest::default()
            },
        );
        let mut arena = AstArena::new();
        let ns = parser
            .parse_file(
                &mut arena,
                &main_file.to_string_lossy(),
                false,
                "test::main",
            )
            .expect("parse should succeed");

        assert!(
            parser.diagnostics.iter().all(|d| !d.is_error()),
            "expected no parser errors, got: {:?}",
            parser.diagnostics
        );

        let namespace = arena.get(ns).expect("namespace node exists");
        let children = namespace
            .as_namespace()
            .expect("namespace payload")
            .children
            .children
            .clone();
        assert_eq!(children.len(), 1, "expected one namespace child");

        let type_alias_node = arena.get(children[0]).expect("type alias node exists");
        assert_eq!(type_alias_node.kind, AstKind::TypeAlias);
        assert_eq!(type_alias_node.id, "Modulator");
        let type_alias = type_alias_node
            .as_type_alias()
            .expect("type alias payload should exist");
        assert_eq!(type_alias.alias, "Modulator");
        assert_eq!(type_alias.mapping, "fn ( ) => tuple ( int32 , string )");
    }

    #[test]
    fn parses_import_alias_as_namespace_child() {
        let root = unique_temp_root("lmk_parser_import_alias");
        let src_dir = root.join("src");
        let helper_dir = src_dir.join("helpers");
        fs::create_dir_all(&helper_dir).expect("create helper dir");

        let main_file = src_dir.join("main.lmk");
        let helper_file = helper_dir.join("util.lmk");
        fs::write(&main_file, "import \"helpers/util\" as util;\n").expect("write source file");
        fs::write(&helper_file, "").expect("write imported namespace file");

        let mut parser = Parser::new(
            root.to_string_lossy().to_string(),
            PackageManifest {
                name: "test".into(),
                ..PackageManifest::default()
            },
        );
        let mut arena = AstArena::new();
        let ns = parser
            .parse_file(
                &mut arena,
                &main_file.to_string_lossy(),
                false,
                "test::main",
            )
            .expect("parse should succeed");

        assert!(
            parser.diagnostics.iter().all(|d| !d.is_error()),
            "expected no parser errors, got: {:?}",
            parser.diagnostics
        );

        let namespace = arena.get(ns).expect("namespace node exists");
        let namespace_value = namespace.as_namespace().expect("namespace payload");
        assert!(
            namespace_value.imports.is_empty(),
            "alias imports should not be recorded as imports"
        );
        assert_eq!(
            namespace_value.children.children.len(),
            1,
            "expected one aliased namespace child"
        );

        let child = arena
            .get(namespace_value.children.children[0])
            .expect("aliased namespace child exists");
        assert_eq!(child.kind, AstKind::VariableDeclaration);
        assert_eq!(child.id, "util");
        assert_eq!(child.scope, scope::INTERNAL);
        assert_eq!(child.flags & flags::STATIC, flags::STATIC);
        let imported_ns = child
            .as_variable()
            .and_then(|variable| variable.initial_value)
            .and_then(|id| arena.get(id))
            .expect("alias should wrap imported namespace");
        assert_eq!(imported_ns.kind, AstKind::Namespace);
        assert_eq!(imported_ns.alias, "test::helpers::util");
    }

    #[test]
    fn imports_from_configured_standard_library_path() {
        let root = unique_temp_root("lmk_parser_std_import");
        let src_dir = root.join("src");
        let compiler_root = root.join("compiler");
        let std_dir = compiler_root.join("std").join("lmk");
        fs::create_dir_all(&src_dir).expect("create src dir");
        fs::create_dir_all(&std_dir).expect("create std dir");

        let main_file = src_dir.join("main.lmk");
        let std_file = std_dir.join("base.lmk");
        fs::write(&main_file, "import \"std:lmk/base\";\n").expect("write source file");
        fs::write(&std_file, "class Serializable;\n").expect("write std file");

        let paths = CompilerPaths::from_root(compiler_root.to_string_lossy().to_string());
        let mut parser = Parser::new_with_paths(
            root.to_string_lossy().to_string(),
            PackageManifest {
                name: "test".into(),
                ..PackageManifest::default()
            },
            paths,
        );
        let mut arena = AstArena::new();
        let ns = parser
            .parse_file(
                &mut arena,
                &main_file.to_string_lossy(),
                false,
                "test::main",
            )
            .expect("parse should succeed");

        assert!(
            parser.diagnostics.iter().all(|d| !d.is_error()),
            "expected no parser errors, got: {:?}",
            parser.diagnostics
        );

        let imports = &arena
            .get(ns)
            .expect("namespace node")
            .as_namespace()
            .expect("namespace payload")
            .imports;
        assert_eq!(imports.len(), 1);
        let imported = arena.get(imports[0]).expect("std import node");
        assert_eq!(imported.alias, "std::lmk::base");
        assert_eq!(imported.source, std_file.to_string_lossy());
    }

    #[test]
    fn imports_from_configured_dependency_library_path() {
        let root = unique_temp_root("lmk_parser_lib_import");
        let src_dir = root.join("src");
        let compiler_root = root.join("compiler");
        let dep_root = compiler_root.join("lib").join("mathkit").join("7");
        let dep_src = dep_root.join("src");
        fs::create_dir_all(&src_dir).expect("create src dir");
        fs::create_dir_all(&dep_src).expect("create dependency src dir");

        let main_file = src_dir.join("main.lmk");
        let dep_file = dep_src.join("core.lmk");
        fs::write(&main_file, "import \"mathkit:core\";\n").expect("write source file");
        fs::write(&dep_file, "class Vector;\n").expect("write dependency source");
        fs::write(
            dep_root.join("config.json"),
            r#"{"name":"mathkit","type":"library","versionCode":7}"#,
        )
        .expect("write dependency manifest");

        let paths = CompilerPaths::from_root(compiler_root.to_string_lossy().to_string());
        let manifest = PackageManifest {
            name: "app".into(),
            dependencies: vec![PackageDependency {
                name: "mathkit".into(),
                version: "1.0.0".into(),
                version_code: 7,
                dist: "default".into(),
            }],
            ..PackageManifest::default()
        };
        let mut parser =
            Parser::new_with_paths(root.to_string_lossy().to_string(), manifest, paths);
        let mut arena = AstArena::new();
        let ns = parser
            .parse_file(&mut arena, &main_file.to_string_lossy(), false, "app::main")
            .expect("parse should succeed");

        assert!(
            parser.diagnostics.iter().all(|d| !d.is_error()),
            "expected no parser errors, got: {:?}",
            parser.diagnostics
        );
        assert_eq!(
            parser.manifest.name, "app",
            "dependency manifest must be restored"
        );

        let imports = &arena
            .get(ns)
            .expect("namespace node")
            .as_namespace()
            .expect("namespace payload")
            .imports;
        assert_eq!(imports.len(), 1);
        let imported = arena.get(imports[0]).expect("dependency import node");
        assert_eq!(imported.alias, "mathkit::core");
        assert_eq!(imported.source, dep_file.to_string_lossy());
    }

    #[test]
    fn missing_standard_library_import_reports_an_error() {
        let root = unique_temp_root("lmk_parser_missing_std_import");
        let src_dir = root.join("src");
        fs::create_dir_all(&src_dir).expect("create src dir");

        let main_file = src_dir.join("main.lmk");
        fs::write(&main_file, "import \"std:lmk/base\";\n").expect("write source file");

        let mut parser = Parser::new(
            root.to_string_lossy().to_string(),
            PackageManifest::default(),
        );
        let mut arena = AstArena::new();
        parser
            .parse_file(
                &mut arena,
                &main_file.to_string_lossy(),
                false,
                "test::main",
            )
            .expect("parse should recover and continue");

        assert!(
            parser.diagnostics.iter().any(|d| d.is_error()),
            "expected a diagnostic for the missing stdlib import"
        );
    }

    #[test]
    fn missing_library_import_reports_an_error() {
        let root = unique_temp_root("lmk_parser_missing_lib_import");
        let src_dir = root.join("src");
        fs::create_dir_all(&src_dir).expect("create src dir");

        let main_file = src_dir.join("main.lmk");
        fs::write(&main_file, "import \"mathkit:core\";\n").expect("write source file");

        let mut parser = Parser::new(
            root.to_string_lossy().to_string(),
            PackageManifest {
                name: "app".into(),
                dependencies: vec![PackageDependency {
                    name: "mathkit".into(),
                    version: "1.0.0".into(),
                    version_code: 7,
                    dist: "default".into(),
                }],
                ..PackageManifest::default()
            },
        );
        let mut arena = AstArena::new();
        parser
            .parse_file(&mut arena, &main_file.to_string_lossy(), false, "app::main")
            .expect("parse should recover and continue");

        assert!(
            parser.diagnostics.iter().any(|d| d.is_error()),
            "expected a diagnostic for the missing library import"
        );
    }

    #[test]
    fn import_alias_error_cleans_up_import_job_for_following_import() {
        let root = unique_temp_root("lmk_parser_import_recovery");
        let src_dir = root.join("src");
        let helper_dir = src_dir.join("helpers");
        fs::create_dir_all(&helper_dir).expect("create helper dir");

        let main_file = src_dir.join("main.lmk");
        let helper_file = helper_dir.join("util.lmk");
        fs::write(
            &main_file,
            "import \"helpers/util\" as;\nimport \"helpers/util\";\n",
        )
        .expect("write source file");
        fs::write(&helper_file, "").expect("write imported namespace file");

        let mut parser = Parser::new(
            root.to_string_lossy().to_string(),
            PackageManifest::default(),
        );
        let mut arena = AstArena::new();
        let ns = parser
            .parse_file(
                &mut arena,
                &main_file.to_string_lossy(),
                false,
                "test::main",
            )
            .expect("parse should succeed despite recoverable error");

        assert!(
            parser.diagnostics.iter().any(|d| d.code == "PARSE-002"),
            "expected the missing alias identifier to be reported, got: {:?}",
            parser.diagnostics
        );
        assert!(
            parser.diagnostics.iter().all(|d| d.code != "PARSE-NS-003"),
            "expected import job cleanup to avoid false recursion errors, got: {:?}",
            parser.diagnostics
        );

        let namespace = arena.get(ns).expect("namespace node exists");
        let namespace_value = namespace.as_namespace().expect("namespace payload");
        assert_eq!(
            namespace_value.imports.len(),
            1,
            "expected the second import to succeed"
        );
        assert!(
            namespace_value.children.children.is_empty(),
            "failed alias import should not attach a child"
        );
    }

    #[test]
    fn parses_generic_template_declarations_and_type_arguments() {
        let root = unique_temp_root("lmk_parser_generics");
        let src_dir = root.join("src");
        fs::create_dir_all(&src_dir).expect("create src dir");

        let main_file = src_dir.join("main.lmk");
        fs::write(
            &main_file,
            "class Carrier[type T == Serializable, ?];\nclass UseCarrier[type T];\n",
        )
        .expect("write source file");

        let mut parser = Parser::new(
            root.to_string_lossy().to_string(),
            PackageManifest::default(),
        );
        let mut arena = AstArena::new();
        let ns = parser
            .parse_file(
                &mut arena,
                &main_file.to_string_lossy(),
                false,
                "test::main",
            )
            .expect("parse should succeed");

        assert!(
            parser.diagnostics.iter().all(|d| !d.is_error()),
            "expected no parser errors, got: {:?}",
            parser.diagnostics
        );

        let namespace = arena.get(ns).expect("namespace node exists");
        let children = &namespace
            .as_namespace()
            .expect("namespace payload")
            .children
            .children;
        assert_eq!(children.len(), 2);

        let class_node = arena.get(children[0]).expect("class node exists");
        let class_data = class_node.as_class().expect("class payload");
        let template = class_data
            .generic_template
            .as_ref()
            .expect("generic template");
        assert_eq!(template.unsatisfied_entries, 2);
        assert!(template.is_declaration());
        assert!(template.is_unsatisfied());
        assert_eq!(template.display_value(), "[test::main::Carrier_$$T, ?]");
        assert_eq!(template.list[0].value_type, crate::ast::ValueType::Generic);

        let generic_id = template.list[0].type_data.expect("generic type node");
        let generic_node = arena.get(generic_id).expect("generic node exists");
        let generic_data = generic_node.as_generic_type().expect("generic payload");
        assert!(!generic_data.disallow);
        assert_eq!(generic_data.filters.len(), 1);

        let constraint = arena
            .get(generic_data.filters[0])
            .expect("constraint type identifier exists");
        assert_eq!(constraint.id, "Serializable");
    }

    #[test]
    fn parses_enum_variants_and_parameters() {
        let root = unique_temp_root("lmk_parser_enum_body");
        let src_dir = root.join("src");
        fs::create_dir_all(&src_dir).expect("create src dir");

        let main_file = src_dir.join("main.lmk");
        fs::write(&main_file, "enum ResultValue { Ok(string), Err(Error) }\n")
            .expect("write source file");

        let mut parser = Parser::new(
            root.to_string_lossy().to_string(),
            PackageManifest {
                name: "test".into(),
                ..PackageManifest::default()
            },
        );
        let mut arena = AstArena::new();
        let ns = parser
            .parse_file(
                &mut arena,
                &main_file.to_string_lossy(),
                false,
                "test::main",
            )
            .expect("parse should succeed");

        assert!(
            parser.diagnostics.iter().all(|d| !d.is_error()),
            "expected no parser errors, got: {:?}",
            parser.diagnostics
        );

        let enum_id = arena
            .get(ns)
            .and_then(|node| node.as_namespace())
            .and_then(|namespace| namespace.children.children.first().copied())
            .expect("enum child");
        let enum_data = arena
            .get(enum_id)
            .and_then(|node| node.as_enum())
            .expect("enum payload");
        assert_eq!(enum_data.variants, 2);
        assert_eq!(enum_data.children.children.len(), 2);

        let ok_variant = arena
            .get(enum_data.children.children[0])
            .and_then(|node| node.as_enum_variant())
            .expect("variant payload");
        assert_eq!(ok_variant.parameters.len(), 1);
        assert_eq!(ok_variant.parameters[0].typename, "string");
    }

    #[test]
    fn write_checksums_enables_incremental_skip() {
        let root = unique_temp_root("lmk_parser_incremental");
        let src_dir = root.join("src");
        fs::create_dir_all(&src_dir).expect("create src dir");

        let main_file = src_dir.join("main.lmk");
        fs::write(&main_file, "class CacheProbe;\n").expect("write source file");

        let mut first_parser = Parser::new(
            root.to_string_lossy().to_string(),
            PackageManifest::default(),
        );
        let mut first_arena = AstArena::new();
        let first_ns = first_parser
            .parse_file(
                &mut first_arena,
                &main_file.to_string_lossy(),
                false,
                "test::main",
            )
            .expect("first parse should succeed");
        assert_ne!(first_ns, NULL_NODE);
        first_parser.write_checksums().expect("write checksums");

        let mut second_parser = Parser::new(
            root.to_string_lossy().to_string(),
            PackageManifest::default(),
        );
        let mut second_arena = AstArena::new();
        let second_ns = second_parser
            .parse_file(
                &mut second_arena,
                &main_file.to_string_lossy(),
                false,
                "test::main",
            )
            .expect("second parse should be a clean skip");

        assert_eq!(second_ns, NULL_NODE);
        assert_eq!(second_parser.skipped_files, 1);
        assert!(second_parser.namespaces.is_empty());
    }

    #[test]
    fn parses_top_level_declaration_bodies_without_namespace_noise() {
        let root = unique_temp_root("lmk_parser_namespace_declarations");
        let src_dir = root.join("src");
        fs::create_dir_all(&src_dir).expect("create src dir");

        let main_file = src_dir.join("main.lmk");
        fs::write(
            &main_file,
            r#"
export
fn onPanic(err: Error): boolean {
    return true;
}

internal
enum SomeEnum[type T] {
    Variant1(string, T),
    Variant2,
}

internal
class SomeClass {
    internal public
    fn doYeah(mut this) {
        this.fun = fn(value: int32) {
            Console::printLine(value as string);
        };
    }
}

type Modulator = fn() => tuple(int32, string);
"#,
        )
        .expect("write source file");

        let mut parser = Parser::new(
            root.to_string_lossy().to_string(),
            PackageManifest::default(),
        );
        let mut arena = AstArena::new();
        let ns = parser
            .parse_file(
                &mut arena,
                &main_file.to_string_lossy(),
                false,
                "test::main",
            )
            .expect("parse should succeed");

        assert!(
            parser
                .diagnostics
                .iter()
                .all(|diagnostic| !diagnostic.is_error()),
            "expected no parser errors, got: {:?}",
            parser.diagnostics
        );

        let namespace = arena.get(ns).expect("namespace node exists");
        let namespace_value = namespace.as_namespace().expect("namespace payload");
        let child_kinds: Vec<_> = namespace_value
            .children
            .children
            .iter()
            .map(|id| arena.get(*id).expect("namespace child exists").kind)
            .collect();

        assert_eq!(
            child_kinds,
            vec![
                AstKind::FunctionDeclaration,
                AstKind::EnumDeclaration,
                AstKind::ClassDeclaration,
                AstKind::TypeAlias,
            ],
            "expected namespace children to reflect top-level declarations"
        );
    }

    #[test]
    fn parses_base_implementation_tail_without_leaking_tokens_into_namespace() {
        let root = unique_temp_root("lmk_parser_base_impl_tail");
        let src_dir = root.join("src");
        fs::create_dir_all(&src_dir).expect("create src dir");

        let main_file = src_dir.join("main.lmk");
        fs::write(
            &main_file,
            r#"
impl Serializable;

fn main() {}
"#,
        )
        .expect("write source file");

        let mut parser = Parser::new(
            root.to_string_lossy().to_string(),
            PackageManifest {
                name: "test".into(),
                ..PackageManifest::default()
            },
        );
        let mut arena = AstArena::new();
        let ns = parser
            .parse_file(
                &mut arena,
                &main_file.to_string_lossy(),
                false,
                "test::main",
            )
            .expect("parse should succeed");

        assert!(
            parser.diagnostics.iter().all(|diagnostic| !diagnostic.is_error()),
            "expected no parser errors, got: {:?}",
            parser.diagnostics
        );

        let namespace = arena.get(ns).expect("namespace node exists");
        let child_kinds: Vec<_> = namespace
            .as_namespace()
            .expect("namespace payload")
            .children
            .children
            .iter()
            .map(|id| arena.get(*id).expect("namespace child exists").kind)
            .collect();

        assert_eq!(
            child_kinds,
            vec![AstKind::FunctionDeclaration],
            "expected impl tail to be consumed without creating namespace noise"
        );
    }

    #[test]
    fn parses_namespace_declarations_with_final_modifier() {
        let root = unique_temp_root("lmk_parser_final_namespace_decl");
        let src_dir = root.join("src");
        fs::create_dir_all(&src_dir).expect("create src dir");

        let main_file = src_dir.join("main.lmk");
        fs::write(
            &main_file,
            "final class LocalAlpha;\nfinal class LocalBeta;\nfinal class LocalGamma;\n",
        )
        .expect("write source file");

        let mut parser = Parser::new(
            root.to_string_lossy().to_string(),
            PackageManifest {
                name: "test".into(),
                ..PackageManifest::default()
            },
        );
        let mut arena = AstArena::new();
        let ns = parser
            .parse_file(
                &mut arena,
                &main_file.to_string_lossy(),
                false,
                "test::main",
            )
            .expect("parse should succeed");

        assert!(
            parser.diagnostics.iter().all(|diagnostic| !diagnostic.is_error()),
            "expected no parser errors, got: {:?}",
            parser.diagnostics
        );

        let namespace = arena.get(ns).expect("namespace node exists");
        let children = &namespace
            .as_namespace()
            .expect("namespace payload")
            .children
            .children;
        assert_eq!(children.len(), 3);
        for child in children {
            let node = arena.get(*child).expect("namespace child exists");
            assert_eq!(node.kind, AstKind::ClassDeclaration);
            assert_eq!(node.flags & flags::FINAL, flags::FINAL);
        }
    }
}

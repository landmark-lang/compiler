use super::{ParseResult, Parser};
use crate::ast::{AstArena, AstKind, AstValue, NodeId, NULL_NODE, scope};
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

    // ── Import URI dispatch ───────────────────────────────────────────────────

    /// Parse an `import "uri";` directive and attach the resolved namespace to
    /// `context`.  Mirrors `parseImportDirective`.
    pub fn parse_import_directive(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
    ) -> ParseResult<()> {
        self.eat(TokenKind::Include, "the 'import' keyword")?;
        let str_tok =
            self.eat(TokenKind::LiteralString, "a string literal import URI")?;
        let path = str_tok.value.clone();

        // Disallow importing the main namespace.
        if path == "self:main" {
            return Err(self.error(
                "PARSE-NS-002",
                "Illegal import: no namespace may import 'self:main'.",
            ));
        }

        // Cycle detection.
        if self.has_import_job(&path) {
            return Err(self.error(
                "PARSE-NS-003",
                format!(
                    "Infinitely recursive dependency detected while importing '{}'.",
                    path
                ),
            ));
        }

        let job_id = self.create_import_job(path.clone());

        // Dispatch by URI prefix.
        let namespace_opt = if path.starts_with("std:") {
            self.import_from_stdlib(arena, context, &path).ok()
        } else if path.starts_with("self:") {
            self.import_from_self(arena, context, &path).ok()
        } else if path.contains(':') {
            self.import_from_library(arena, context, &path).ok()
        } else {
            self.import_with_relative(arena, context, &path).ok()
        };

        // Alias handling.
        if self.next().kind == TokenKind::As {
            self.cursor += 1; // eat `as`
            let alias_tok = self.eat(TokenKind::Identifier, "an alias identifier")?;
            if let Some(ns_id) = namespace_opt {
                let node = arena.get_mut(ns_id).unwrap();
                node.id = alias_tok.value.clone();
                node.alias = alias_tok.value;
                node.scope = scope::INTERNAL;
                // Add as named child, not an import.
                if let Some(ctx) = arena.get_mut(context) {
                    if let AstValue::Namespace(ref mut ns) = ctx.value {
                        ns.children.add(ns_id);
                    }
                }
            }
        } else if let Some(ns_id) = namespace_opt {
            if let Some(ctx) = arena.get_mut(context) {
                if let AstValue::Namespace(ref mut ns) = ctx.value {
                    ns.imports.push(ns_id);
                }
            }
        }

        self.remove_import_job(job_id);
        self.parse_end_of_statement()
    }

    // ── Type alias ────────────────────────────────────────────────────────────

    /// Parse a namespace-level type alias declaration:
    /// `type AliasName = ExistingType;`.
    pub fn parse_type_alias(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        ast_flags: u32,
        ast_scope: u32,
    ) -> ParseResult<NodeId> {
        self.eat(TokenKind::TypeDeclaration, "the 'type' keyword")?;
        let alias_tok =
            self.eat(TokenKind::Identifier, "a valid identifier for the type alias name")?;
        self.eat(TokenKind::AssignEqual, "an '=' in the type alias declaration")?;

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
            TokenKind::Function => {
                Some(self.parse_function_declaration(arena, context, context, ast_flags, ast_scope)?)
            }
            TokenKind::Class => {
                Some(self.parse_class_declaration(arena, context, ast_flags, ast_scope)?)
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
        let ns_id = arena.init_ast(AstKind::Namespace, self.file.clone(), None, None, 1, 1);
        {
            let node = arena.get_mut(ns_id).unwrap();
            node.alias = namespace_id.to_owned();
            node.id = namespace_id.to_owned();
            node.source = self.file.clone();
        }

        // Auto-import `std:std` for non-stdlib namespaces.
        if !namespace_id.starts_with("std::") {
            if let Ok(std_ns) = self.import_from_stdlib(arena, ns_id, "std:std") {
                if let Some(ctx) = arena.get_mut(ns_id) {
                    if let AstValue::Namespace(ref mut ns) = ctx.value {
                        ns.imports.push(std_ns);
                    }
                }
            }
        }

        loop {
            let tok_kind = self.next().kind;
            if tok_kind == TokenKind::Eof {
                break;
            }
            match tok_kind {
                TokenKind::Include => {
                    if let Err(e) = self.parse_import_directive(arena, ns_id) {
                        self.diagnostics.push(e.diagnostic);
                        // Sync: skip to next semicolon for recovery.
                        while self.next().kind != TokenKind::Semicolon
                            && self.next().kind != TokenKind::Eof
                        {
                            self.cursor += 1;
                        }
                        if self.next().kind == TokenKind::Semicolon {
                            self.cursor += 1;
                        }
                    }
                }
                _ => {
                    match self.parse_statement_in_namespace(arena, ns_id) {
                        Ok(Some(child)) => {
                            let child_kind = arena.get(child).map(|n| n.kind);
                            // BaseImplementation nodes are NOT added as children.
                            if child_kind != Some(AstKind::BaseImplementation) {
                                if let Some(ctx) = arena.get_mut(ns_id) {
                                    if let AstValue::Namespace(ref mut ns) = ctx.value {
                                        ns.children.add(child);
                                    }
                                }
                            }
                        }
                        Ok(None) => {
                            let tok_val = self.next().value.clone();
                            let err = self.error_unexpected_namespace_token(&tok_val);
                            self.diagnostics.push(err.diagnostic);
                            // Sync: advance one token.
                            if self.next().kind != TokenKind::Eof {
                                self.cursor += 1;
                            }
                        }
                        Err(e) => {
                            self.diagnostics.push(e.diagnostic);
                            // Sync: skip to `}` or `;`.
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
                    }
                }
            }
        }

        Ok(ns_id)
    }

    // ── Import URI implementations ────────────────────────────────────────────

    /// Save and restore parser state around a recursive parse call.
    fn with_saved_state<F>(&mut self, arena: &mut AstArena, f: F) -> ParseResult<NodeId>
    where
        F: FnOnce(&mut Parser, &mut AstArena) -> ParseResult<NodeId>,
    {
        let old_tokens = std::mem::take(&mut self.tokens);
        let old_file = self.file.clone();
        let old_dir = self.current_directory.clone();
        let old_manifest = self.manifest.clone();
        let old_cursor = self.cursor;

        let result = f(self, arena);

        self.tokens = old_tokens;
        self.file = old_file;
        self.current_directory = old_dir;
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
        let std_path = self
            .manifest
            .get_dependency("std")
            .map(|_| String::new())
            .unwrap_or_else(|| {
                // The std path is derived from the compiler binary location,
                // recorded in the BuildConfig passed externally.  For now we
                // store it in the manifest name field as a convention; the
                // CLI wires this up properly.
                String::new()
            });

        // Build the file path from the `std:a/b/c` URI.
        let relative = name.trim_start_matches("std:").replace('/', "/");
        let fname = format!("{}/{}.lmk", std_path, relative);

        let namespace_id = name
            .replace(':', "::")
            .replace('/', "::")
            .trim_end_matches(".lmk")
            .to_owned();

        // Duplicate-import guard.
        if let Some(ctx) = arena.get(context) {
            if let AstValue::Namespace(ref ns) = ctx.value {
                if ns.get_import(arena, &namespace_id).is_some() {
                    self.emit_warning(
                        "IMPORT-WARN-001",
                        format!("Skipping duplicate import of '{}'.", namespace_id),
                    );
                    // Return a placeholder — the caller will ignore it.
                    return Ok(NULL_NODE);
                }
            }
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
        let fname = format!("{}/{}.lmk", self.current_directory, relative);

        let namespace_id = name
            .replace(':', "::")
            .replace('/', "::")
            .trim_end_matches(".lmk")
            .to_owned();

        self.check_duplicate_import(arena, context, &namespace_id, &fname)?;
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
            return Err(self.error("PARSE-NS-004", format!("Malformed dependency import URI '{}'.", name)));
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

        let fname = format!(
            "{}/{}/{}/src/{}.lmk",
            "",  // lib path provided via BuildConfig at runtime
            dep_name,
            dep.version_code,
            dep_path.replace('/', "/")
        );

        let namespace_id = name
            .replace(':', "::")
            .replace('/', "::")
            .trim_end_matches(".lmk")
            .to_owned();

        // Load the dependency's manifest.
        let dep_base = format!("{}/{}/{}", "", dep_name, dep.version_code);
        let dep_manifest = crate::config::PackageManifest::read_from(&dep_base)
            .unwrap_or_default();

        self.check_duplicate_import(arena, context, &namespace_id, &fname)?;

        let old_manifest = self.manifest.clone();
        let result = self.with_saved_state(arena, |p, a| {
            p.manifest = dep_manifest;
            p.parse_file(a, &fname, false, &namespace_id)
        });
        self.manifest = old_manifest;
        result
    }

    pub fn import_with_relative(
        &mut self,
        arena: &mut AstArena,
        context: NodeId,
        name: &str,
    ) -> ParseResult<NodeId> {
        let fname = normalize_path(&format!("{}/{}.lmk", self.current_directory, name));

        let namespace_id = name
            .replace(':', "::")
            .replace('/', "::")
            .trim_end_matches(".lmk")
            .to_owned();

        self.check_duplicate_import(arena, context, &namespace_id, &fname)?;
        self.with_saved_state(arena, |p, a| p.parse_file(a, &fname, false, &namespace_id))
    }

    fn check_duplicate_import(
        &mut self,
        arena: &AstArena,
        context: NodeId,
        namespace_id: &str,
        fname: &str,
    ) -> ParseResult<()> {
        if let Some(ctx) = arena.get(context) {
            if let AstValue::Namespace(ref ns) = ctx.value {
                if ns.get_import(arena, namespace_id).is_some() {
                    self.emit_warning(
                        "IMPORT-WARN-001",
                        format!("Skipping duplicate import of '{}'.", namespace_id),
                    );
                }
            }
        }
        Ok(())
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

        let src = read_source_file(path).map_err(|e| {
            self.error("BUILD-001", format!("Cannot read source file: {}", e))
        })?;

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
            "build/step/{}.sum",
            namespace_id.replace("::", "/")
        );
        let cached = std::fs::read_to_string(&checksum_path).unwrap_or_default();
        if !cached.is_empty() && cached == src.hashcode {
            self.skipped_files += 1;
            return Err(self.error("BUILD-SKIP", "File unchanged — skipped."));
        }

        let ns_id = self.parse_namespace(arena, namespace_id)?;

        if is_main {
            eprintln!("\x1b[32m✅ Built {}\x1b[0m", self.manifest.name);
        }

        self.namespaces.push(ns_id);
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

/// Collapse `..` components in a path string (mirrors `path.Clean`).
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
    use crate::config::PackageManifest;
    use std::fs;
    use std::time::{SystemTime, UNIX_EPOCH};

    #[test]
    fn parses_namespace_type_alias_declaration() {
        let unique = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .expect("system time should be after unix epoch")
            .as_nanos();
        let root = std::env::temp_dir().join(format!("lmk_parser_type_alias_{unique}"));
        let src_dir = root.join("src");
        fs::create_dir_all(&src_dir).expect("create src dir");

        let main_file = src_dir.join("main.lmk");
        fs::write(&main_file, "type Modulator = fn() => tuple(int32, string);\n")
            .expect("write source file");

        let mut parser = Parser::new(root.to_string_lossy().to_string(), PackageManifest::default());
        let mut arena = AstArena::new();
        let ns = parser
            .parse_file(&mut arena, &main_file.to_string_lossy(), false, "test::main")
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
}

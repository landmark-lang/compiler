pub mod base;
pub mod class;
pub mod consts;
#[path = "enum.rs"]
pub mod enum_;
pub mod expression;
pub mod function;
pub mod generics;
#[path = "impl.rs"]
pub mod impls;
pub mod literals;
pub mod preprocessor;
pub mod statement;
#[path = "type_inference.rs"]
pub mod type_inference;
pub mod types;

/// Import URI resolver and namespace graph (legacy/shared resolver helpers).
///
/// Responsibilities:
/// - Canonicalize module IDs independent of path separators and platform.
/// - Detect import cycles with full chain reporting.
/// - Map URI forms (`std:`, `self:`, `dependency:`, relative) to file paths.
use std::collections::{HashMap, HashSet};
use std::sync::{Arc, RwLock};

use crate::ast::{AstArena, AstKind, AstValue, DataType, NodeId, ValueType};
use crate::config::{BuildConfig, Diagnostic, DiagnosticDomain};
use crate::parser::types::ResolvedContext;

#[derive(Debug, Clone, Default)]
pub struct LmkTypeMetadata {
    pub alias: String,
    pub type_id: u64,
    pub runtime_alias: String,
    pub type_node: Option<DataType>,
}

#[derive(Debug, Clone, Default)]
pub struct LmkAstResolver {
    pub parser_root: String,
    pub current_namespace: Option<NodeId>,
    pub contexts: Vec<ResolvedContext>,
    pub type_metadata_map: HashMap<u64, LmkTypeMetadata>,
    pub type_alias_map: HashMap<String, LmkTypeMetadata>,
    pub arena: Arc<RwLock<AstArena>>,
    pub diagnostics: Vec<Diagnostic>,
    pub global_type_id_counter: u64,
    /// Cache for generic function instantiation results.
    /// Key: (generic function declaration NodeId, concrete call signature).
    /// Value: (matched NodeId, substituted return type).
    pub generic_substitution_cache: HashMap<(NodeId, String), (NodeId, Option<DataType>)>,
    /// Cache for generic type-parameter lookups across class/enum/base/function boundaries.
    /// Key: (context AST NodeId, generic type parameter name).
    /// Value: (enclosing_class, enclosing_function) from try_resolve_with_generic_template.
    pub generic_type_param_cache: HashMap<(NodeId, String), (Option<NodeId>, Option<NodeId>)>,
}

impl LmkAstResolver {
    pub fn new(parser_root: impl Into<String>, arena: Arc<RwLock<AstArena>>) -> Self {
        Self {
            parser_root: parser_root.into(),
            current_namespace: None,
            contexts: Vec::new(),
            type_metadata_map: HashMap::new(),
            type_alias_map: HashMap::new(),
            arena,
            diagnostics: Vec::new(),
            global_type_id_counter: 0,
            generic_substitution_cache: HashMap::new(),
            generic_type_param_cache: HashMap::new(),
        }
    }

    pub fn push_context(&mut self, context: ResolvedContext) {
        self.contexts.push(context);
    }

    pub fn pop_context(&mut self) -> Option<ResolvedContext> {
        self.contexts.pop()
    }

    pub fn current_context(&self) -> Option<&ResolvedContext> {
        self.contexts.last()
    }

    pub fn current_context_mut(&mut self) -> Option<&mut ResolvedContext> {
        self.contexts.last_mut()
    }

    pub fn next_type_id(&mut self) -> u64 {
        self.global_type_id_counter += 1;
        self.global_type_id_counter
    }

    pub fn emit_error(&mut self, code: &'static str, message: String, ast: NodeId) {
        let (source, line, col) = {
            let arena = match self.arena.read().ok() {
                Some(a) => a,
                None => return self.diagnostics.push(Diagnostic::error(
                    code,
                    DiagnosticDomain::Resolution,
                    message,
                    None,
                )),
            };
            match arena.get(ast) {
                Some(n) => (n.source.clone(), n.line, n.column),
                None => ("<unknown>".to_owned(), 0, 0),
            }
        };
        self.diagnostics.push(Diagnostic::error(
            code,
            DiagnosticDomain::Resolution,
            format!("{} (at {}:{},{})", message, source, line, col),
            None,
        ));
    }

    pub fn get_data_type(&self, ast: NodeId) -> Option<DataType> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        match &node.value {
            AstValue::Identifier(identifier) => identifier.data_type.clone(),
            AstValue::Expression(expression) => expression.data_type.clone(),
            AstValue::Function(function) => function.return_type.clone(),
            AstValue::Variable(variable) => variable.data_type.clone(),
            AstValue::FunctionCall(call) => call.data_type.clone(),
            AstValue::ObjectLiteral(object) => object.data_type.clone(),
            AstValue::EnumVariant(variant) => variant.data_type.clone(),
            AstValue::Literal(_) => literal_data_type(node.kind),
            _ if node.kind == AstKind::TypeIdentifier => Some(DataType {
                type_data: Some(ast),
                typename: if node.alias.is_empty() {
                    node.id.clone()
                } else {
                    node.alias.clone()
                },
                value_type: ValueType::Object,
                template: None,
                is_reference_type: false,
            }),
            _ => None,
        }
    }

    pub fn get_value_type(&self, ast: NodeId) -> ValueType {
        self.get_data_type(ast)
            .map(|t| t.value_type)
            .unwrap_or(ValueType::Unknown)
    }

    pub fn lookup_symbol_in_namespace(
        &self,
        arena: &AstArena,
        namespace_id: NodeId,
        id: &str,
    ) -> Option<NodeId> {
        let mut visited = std::collections::HashSet::new();
        self.lookup_in_namespace_impl(arena, namespace_id, id, &mut visited)
    }

    fn lookup_in_namespace_impl(
        &self,
        arena: &AstArena,
        namespace_id: NodeId,
        id: &str,
        visited: &mut std::collections::HashSet<NodeId>,
    ) -> Option<NodeId> {
        if !visited.insert(namespace_id) {
            return None;
        }
        let node = arena.get(namespace_id)?;
        let ns = node.as_namespace()?;
        for &child in &ns.children.children {
            if let Some(n) = arena.get(child) {
                if n.id == id {
                    return Some(child);
                }
            }
        }
        for &import_id in &ns.imports {
            if let Some(found) = self.lookup_in_namespace_impl(arena, import_id, id, visited) {
                return Some(found);
            }
        }
        None
    }

    pub fn set_data_type(&mut self, ast: NodeId, data_type: DataType) {
        if let Ok(mut arena) = self.arena.write() {
            if let Some(node) = arena.get_mut(ast) {
                match &mut node.value {
                    AstValue::Identifier(x) => x.data_type = Some(data_type),
                    AstValue::Expression(x) => x.data_type = Some(data_type),
                    AstValue::Variable(x) => x.data_type = Some(data_type),
                    AstValue::FunctionCall(x) => x.data_type = Some(data_type),
                    AstValue::ObjectLiteral(x) => x.data_type = Some(data_type),
                    AstValue::EnumVariant(x) => x.data_type = Some(data_type),
                    _ => {}
                }
            }
        }
    }

    pub fn get_fn_generic_template(&self, ast: NodeId) -> Option<Option<crate::ast::GenericTemplate>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let f = node.as_function()?;
        Some(f.generic_template.clone().map(|t| *t))
    }

    pub fn get_fn_return_type(&self, ast: NodeId) -> Option<Option<DataType>> {
        let arena = self.arena.read().ok()?;
        let node = arena.get(ast)?;
        let f = node.as_function()?;
        Some(f.return_type.clone())
    }
}

fn literal_data_type(kind: AstKind) -> Option<DataType> {
    let typename = match kind {
        AstKind::StringLiteral => "string",
        AstKind::IntLiteral => "int",
        AstKind::LongLiteral => "int128",
        AstKind::BooleanLiteral => "boolean",
        AstKind::ContextLiteral => "Context",
        AstKind::CharacterLiteral => "byte",
        AstKind::FloatLiteral => "float",
        AstKind::NullLiteral => "any",
        _ => return None,
    };

    Some(DataType {
        type_data: None,
        typename: typename.to_owned(),
        value_type: ValueType::Object,
        template: None,
        is_reference_type: false,
    })
}

// ── URI mode ──────────────────────────────────────────────────────────────────

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum ImportUriMode {
    /// `std:path/to/module`
    Stdlib,
    /// `self:path/to/module`
    SelfProject,
    /// `dep_name:path/to/module`
    Dependency(String),
    /// Relative path (no `:` prefix)
    Relative,
}

/// Parse a raw import URI string into its mode and the path segment.
pub fn classify_uri(uri: &str) -> (ImportUriMode, &str) {
    if let Some(rest) = uri.strip_prefix("std:") {
        (ImportUriMode::Stdlib, rest)
    } else if let Some(rest) = uri.strip_prefix("self:") {
        (ImportUriMode::SelfProject, rest)
    } else if let Some(colon) = uri.find(':') {
        let dep = &uri[..colon];
        let rest = &uri[colon + 1..];
        (ImportUriMode::Dependency(dep.to_owned()), rest)
    } else {
        (ImportUriMode::Relative, uri)
    }
}

// ── Namespace-ID canonicalization ─────────────────────────────────────────────

/// Derive a stable namespace ID from a raw import URI.
///
/// Example: `"std:lmk/base"` → `"std::lmk::base"`.
/// Trailing `.lmk` extension is stripped.
pub fn uri_to_namespace_id(uri: &str) -> String {
    uri.replace(':', "::")
        .replace('/', "::")
        .trim_end_matches(".lmk")
        .to_owned()
}

/// Derive a stable file path from a raw import URI, given the compiler paths
/// and the current file's directory (for relative imports).
pub fn uri_to_file_path(
    uri: &str,
    current_dir: &str,
    config: &BuildConfig,
) -> Result<String, String> {
    let (mode, rest) = classify_uri(uri);
    let path = match mode {
        ImportUriMode::Stdlib => {
            format!("{}/{}.lmk", config.paths.std, rest.replace('/', "/"))
        }
        ImportUriMode::SelfProject => {
            format!("{}/{}.lmk", current_dir, rest.replace('/', "/"))
        }
        ImportUriMode::Dependency(ref dep) => {
            let dep_info = config
                // BuildConfig doesn't hold the manifest directly; we just
                // produce the path pattern; the parser resolves the version.
                .working_directory
                .as_str();
            // TODO(stable-parity): resolve exact dependency version from manifest
            // once BuildConfig exposes dependency metadata directly.
            let resolved_version = "0";
            format!(
                "{}/lib/{}/{}/src/{}.lmk",
                dep_info,
                dep,
                resolved_version,
                rest.replace('/', "/")
            )
        }
        ImportUriMode::Relative => normalize_path(&format!("{}/{}.lmk", current_dir, rest)),
    };
    Ok(path)
}

// ── Import graph (cycle detection) ────────────────────────────────────────────

/// A directed import graph used to detect cycles in the module dependency
/// tree.  Nodes are namespace IDs (canonical strings).
#[derive(Debug, Default)]
pub struct ImportGraph {
    /// adjacency list: from → set of tos
    edges: HashMap<String, HashSet<String>>,
}

impl ImportGraph {
    pub fn new() -> Self {
        Self::default()
    }

    /// Record that `from` imports `to`.
    pub fn add_edge(&mut self, from: impl Into<String>, to: impl Into<String>) {
        self.edges.entry(from.into()).or_default().insert(to.into());
    }

    /// Detect cycles and return the first cycle found as a path vector, or
    /// `None` if the graph is acyclic.
    pub fn find_cycle(&self) -> Option<Vec<String>> {
        let mut visited: HashSet<String> = HashSet::new();
        let mut stack: Vec<String> = Vec::new();

        for start in self.edges.keys() {
            if !visited.contains(start.as_str()) {
                if let Some(cycle) = self.dfs(start, &mut visited, &mut stack) {
                    return Some(cycle);
                }
            }
        }
        None
    }

    fn dfs(
        &self,
        node: &str,
        visited: &mut HashSet<String>,
        stack: &mut Vec<String>,
    ) -> Option<Vec<String>> {
        if stack.iter().any(|s| s == node) {
            // Cycle detected — build the chain.
            let start = stack.iter().position(|n| n == node).unwrap();
            let mut cycle = stack[start..].to_vec();
            cycle.push(node.to_owned());
            return Some(cycle);
        }
        if visited.contains(node) {
            return None;
        }
        visited.insert(node.to_owned());
        stack.push(node.to_owned());

        if let Some(neighbors) = self.edges.get(node) {
            for neighbor in neighbors {
                if let Some(cycle) = self.dfs(neighbor, visited, stack) {
                    return Some(cycle);
                }
            }
        }

        stack.pop();
        None
    }

    /// Produce diagnostics for any cycles found in the graph.
    pub fn cycle_diagnostics(&self) -> Vec<Diagnostic> {
        let mut diags = Vec::new();
        if let Some(cycle) = self.find_cycle() {
            let chain = cycle.join(" → ");
            diags.push(Diagnostic::error(
                "MODULE-001",
                DiagnosticDomain::Module,
                format!("Import cycle detected: {}", chain),
                None,
            ));
        }
        diags
    }
}

// ── Path normalization ────────────────────────────────────────────────────────

/// Collapse `.` and `..` segments (platform-independent, Unix-style).
pub fn normalize_path(path: &str) -> String {
    let mut parts: Vec<&str> = Vec::new();
    for segment in path.split('/') {
        match segment {
            ".." => {
                if !parts.is_empty() {
                    parts.pop();
                }
            }
            "" | "." => {}
            other => parts.push(other),
        }
    }
    let joined = parts.join("/");
    if path.starts_with('/') {
        format!("/{}", joined)
    } else {
        joined
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn stdlib_uri_mode() {
        let (mode, rest) = classify_uri("std:lmk/base");
        assert_eq!(mode, ImportUriMode::Stdlib);
        assert_eq!(rest, "lmk/base");
    }

    #[test]
    fn self_uri_mode() {
        let (mode, rest) = classify_uri("self:utils/io");
        assert_eq!(mode, ImportUriMode::SelfProject);
        assert_eq!(rest, "utils/io");
    }

    #[test]
    fn dependency_uri_mode() {
        let (mode, rest) = classify_uri("mylib:core/api");
        assert_eq!(mode, ImportUriMode::Dependency("mylib".into()));
        assert_eq!(rest, "core/api");
    }

    #[test]
    fn relative_uri_mode() {
        let (mode, rest) = classify_uri("../helpers");
        assert_eq!(mode, ImportUriMode::Relative);
        assert_eq!(rest, "../helpers");
    }

    #[test]
    fn namespace_id_from_uri() {
        assert_eq!(uri_to_namespace_id("std:lmk/base"), "std::lmk::base");
        assert_eq!(uri_to_namespace_id("self:app/main.lmk"), "self::app::main");
        assert_eq!(uri_to_namespace_id("mylib:core/api"), "mylib::core::api");
    }

    #[test]
    fn path_normalization() {
        assert_eq!(normalize_path("/a/b/../c"), "/a/c");
        assert_eq!(normalize_path("a/./b/c"), "a/b/c");
        assert_eq!(normalize_path("a//b"), "a/b");
    }

    #[test]
    fn cycle_detection_direct() {
        let mut g = ImportGraph::new();
        g.add_edge("a", "b");
        g.add_edge("b", "a");
        assert!(g.find_cycle().is_some());
    }

    #[test]
    fn no_cycle() {
        let mut g = ImportGraph::new();
        g.add_edge("a", "b");
        g.add_edge("b", "c");
        assert!(g.find_cycle().is_none());
    }

    #[test]
    fn cycle_detection_chain() {
        let mut g = ImportGraph::new();
        g.add_edge("a", "b");
        g.add_edge("b", "c");
        g.add_edge("c", "a");
        let cycle = g.find_cycle().unwrap();
        assert!(cycle.contains(&"a".to_owned()));
        assert!(cycle.contains(&"b".to_owned()));
        assert!(cycle.contains(&"c".to_owned()));
    }
}

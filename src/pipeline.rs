use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use tokio::task::JoinSet;

use crate::model::span::SourceSpan;
use crate::model::token::Token;

#[derive(Debug, Clone, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct SourceUnitId {
    pub normalized_abs_path: String,
    pub namespace_id: String,
}

impl SourceUnitId {
    pub fn from_path(path: impl AsRef<Path>) -> std::io::Result<Self> {
        let abs = std::fs::canonicalize(path)?;
        let normalized_abs_path = normalize_path(&abs);
        let namespace_id = path_to_namespace_id(&normalized_abs_path);
        Ok(Self {
            normalized_abs_path,
            namespace_id,
        })
    }

    pub fn stable_key(&self) -> String {
        format!("{}|{}", self.namespace_id, self.normalized_abs_path)
    }
}

#[derive(Debug, Clone)]
pub struct SourceUnit {
    pub id: SourceUnitId,
    pub content: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Diagnostic {
    pub code: &'static str,
    pub message: String,
    pub span: Option<SourceSpan>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct FrontendReport {
    pub source_order: Vec<SourceUnitId>,
    pub token_streams: BTreeMap<SourceUnitId, Vec<Token>>,
    pub diagnostics: Vec<Diagnostic>,
}

pub async fn run_frontend(source_paths: Vec<PathBuf>) -> FrontendReport {
    let mut diagnostics = Vec::new();
    let source_order = discover_source_units(source_paths, &mut diagnostics);

    let token_streams = lex_stage(source_order.clone()).await;
    // Parser/binder/typechecker stages are scaffolds for now but remain explicit
    // and deterministic in ordering so later implementation can drop in safely.
    let token_streams = parse_stage(token_streams);
    let token_streams = bind_stage(token_streams);
    let token_streams = typecheck_stage(token_streams);

    FrontendReport {
        source_order,
        token_streams,
        diagnostics,
    }
}

fn discover_source_units(
    paths: Vec<PathBuf>,
    diagnostics: &mut Vec<Diagnostic>,
) -> Vec<SourceUnitId> {
    let mut units = Vec::new();
    for path in paths {
        match SourceUnitId::from_path(path) {
            Ok(unit) => units.push(unit),
            Err(error) => diagnostics.push(Diagnostic {
                code: "FE-DISCOVER-001",
                message: format!("failed to normalize source unit path: {error}"),
                span: None,
            }),
        }
    }
    units.sort_by_key(SourceUnitId::stable_key);
    units.dedup();
    units
}

async fn lex_stage(source_units: Vec<SourceUnitId>) -> BTreeMap<SourceUnitId, Vec<Token>> {
    let mut join_set = JoinSet::new();
    for source_unit in source_units {
        join_set.spawn(async move {
            let span = SourceSpan::new(&source_unit.normalized_abs_path, 1, 1, 0, 0);
            let tokens = vec![Token::eof(span)];
            (source_unit, tokens)
        });
    }

    let mut result = BTreeMap::new();
    while let Some(next) = join_set.join_next().await {
        if let Ok((source_unit, tokens)) = next {
            result.insert(source_unit, tokens);
        }
    }
    result
}

fn parse_stage(streams: BTreeMap<SourceUnitId, Vec<Token>>) -> BTreeMap<SourceUnitId, Vec<Token>> {
    streams
}

fn bind_stage(streams: BTreeMap<SourceUnitId, Vec<Token>>) -> BTreeMap<SourceUnitId, Vec<Token>> {
    streams
}

fn typecheck_stage(
    streams: BTreeMap<SourceUnitId, Vec<Token>>,
) -> BTreeMap<SourceUnitId, Vec<Token>> {
    streams
}

fn normalize_path(path: &Path) -> String {
    path.to_string_lossy().replace('\\', "/")
}

fn path_to_namespace_id(path: &str) -> String {
    let without_suffix = path.strip_suffix(".lmk").unwrap_or(path);
    without_suffix
        .split('/')
        .filter(|segment| !segment.is_empty())
        .collect::<Vec<_>>()
        .join("::")
}

#[cfg(test)]
mod tests {
    use std::io::Write;

    use super::*;
    use crate::model::token::TokenKind;

    #[tokio::test]
    async fn source_discovery_is_deterministic() {
        let temp =
            std::env::temp_dir().join(format!("landmark_frontend_test_{}", std::process::id()));
        std::fs::create_dir_all(&temp).expect("create temp dir");
        let b_path = temp.join("b.lmk");
        let a_path = temp.join("a.lmk");
        std::fs::File::create(&a_path)
            .and_then(|mut f| f.write_all(b"fn main(){}"))
            .expect("write a.lmk");
        std::fs::File::create(&b_path)
            .and_then(|mut f| f.write_all(b"fn main(){}"))
            .expect("write b.lmk");

        let report = run_frontend(vec![b_path, a_path]).await;
        assert_eq!(report.source_order.len(), 2);
        assert!(report.source_order[0]
            .normalized_abs_path
            .ends_with("/a.lmk"));
        assert!(report.source_order[1]
            .normalized_abs_path
            .ends_with("/b.lmk"));
    }

    #[test]
    fn token_inventory_order_matches_go_baseline_anchor() {
        assert_eq!(TokenKind::Eof as u16, 0);
        assert_eq!(TokenKind::Annotation as u16, 40);
        assert_eq!(TokenKind::Mutable as u16, 68);
        assert_eq!(TokenKind::Label as u16, 88);
        assert_eq!(TokenKind::GenericWildcard as u16, 89);
    }
}

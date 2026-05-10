use std::path::{Path, PathBuf};

#[derive(Debug, Clone, PartialEq, Eq, Hash)]
pub struct SourceLocation {
    pub line: u32,
    pub column: u32,
}

#[derive(Debug, Clone, PartialEq, Eq, Hash)]
pub struct SourceSpan {
    pub source_path: PathBuf,
    pub line: u32,
    pub column: u32,
    pub start: u32,
    pub end: u32,
}

impl SourceSpan {
    pub fn new(
        source_path: impl AsRef<Path>,
        line: u32,
        column: u32,
        start: u32,
        end: u32,
    ) -> Self {
        Self {
            source_path: source_path.as_ref().to_path_buf(),
            line,
            column,
            start,
            end,
        }
    }
}

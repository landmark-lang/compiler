# Frontend Conformance Manifest v1 (M0 bootstrap)

## Token inventory status

- Source of truth: `/home/runner/work/compiler/compiler/compiler/parser/token.go`
- Current status:
  - Declared token kinds: **96**
  - Rust mirror status: **96 mirrored** in `/home/runner/work/compiler/compiler/rust-frontend/src/model/token.rs`
  - Ordinal anchor checks covered by tests:
    - `TokenEof = 0`
    - `TokenAnnotation = 40`
    - `TokenAsync = 67`
    - `TokenLabel = 95`

## Parser production coverage (baseline report)

- Namespace-level production paths currently wired:
  - `import`
  - `base`
  - `impl`
  - `class`
  - `function`
- Declared but incomplete/stubbed:
  - `type alias` (`parseTypeAlias`)
  - full attribute declaration/application semantics
  - complete error-recovery contracts

## Traceability IDs

- `M0-TOK-001`: token inventory freeze from Go `token.go`
- `M0-PAR-001`: namespace declaration dispatch baseline
- `M0-IMP-001`: import URI mode baseline
- `M0-DEF-001`: known stubs and deviations register linkage

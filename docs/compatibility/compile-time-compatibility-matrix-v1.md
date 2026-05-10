# Landmark Compile-Time Compatibility Matrix v1 (Bootstrap)

> Milestone alignment: M0 baseline freeze for the current Go frontend while Rust rewrite scaffolding is introduced.

## Implemented behavior (current Go compiler)

- Token inventory defined in `/home/runner/work/compiler/compiler/compiler/parser/token.go` and produced by `/home/runner/work/compiler/compiler/compiler/parser/lexer.go`.
- Namespace/import URI modes are implemented in `/home/runner/work/compiler/compiler/compiler/parser/namespace.go`:
  - `std:`
  - `self:`
  - `dependency:module`
  - relative imports
- Function identity model is signature-oriented in parser/AST comments and parse paths (`/home/runner/work/compiler/compiler/compiler/parser/ast.go`, `/home/runner/work/compiler/compiler/compiler/parser/function.go`).
- Current frontend parses namespace-level declarations for `base`, `impl`, `class`, and `function` in `/home/runner/work/compiler/compiler/compiler/parser/namespace.go`.
- `#` token is lexed (`TokenAnnotation`) and attribute AST node types exist (`AST_Annotation`, `AST_AttributeDeclaration`).

## Declared/inferred syntax intent

- Full lex → parse → bind → typecheck deterministic frontend contract (milestones M1-M13).
- Stable, structured diagnostics and parser recovery behavior.
- Complete declaration grammar (including type aliases and enums).
- Complete type model and signature canonicalization.
- Complete attribute declaration/application behavior with legality and contract checks.

## Known defect/deviation (baseline)

- `parseTypeAlias` is currently a stub (`/home/runner/work/compiler/compiler/compiler/parser/namespace.go`).
- Checksum write-back is disabled in parser cache path (`/home/runner/work/compiler/compiler/compiler/parser/parser.go`).
- Several milestone-specified behaviors are not yet implemented end-to-end (recovery contracts, full binder/typechecker pipeline, attribute validation).

## Rust rewrite bootstrap mapping

- Rust frontend scaffold introduced at `/home/runner/work/compiler/compiler/rust-frontend`.
- Rust token enum preserves Go token ordinal anchors (EOF, annotation, async, label) and uses deterministic source-unit ordering.
- Tokio-based async stage orchestration is in place for lex stage fan-out while preserving deterministic output ordering.

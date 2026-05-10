# Landmark Rust Frontend (Bootstrap)

This crate is the Rust rewrite starting point for the Landmark compiler frontend.

## Current scope

- Compatibility-critical token model mirror from the Go compiler.
- Deterministic source-unit discovery and ordering.
- Explicit frontend stages:
  - Source discovery
  - Lex
  - Parse (scaffold)
  - Bind (scaffold)
  - Typecheck (scaffold)
  - Frontend report
- Tokio-powered async lex-stage fan-out with deterministic output collection.

## Non-goals in this bootstrap

- Replacing the current Go binary.
- Runtime/stdlib behavior changes.
- Grammar expansion beyond baseline freeze artifacts.

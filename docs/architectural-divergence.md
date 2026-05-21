# Rust Frontend — Architectural Divergence from Go Frontend

This document catalogs significant architectural differences between the Rust
(`stable` branch) and Go (`golang-version` branch) implementations of the
Landmark compiler front end.

## 1. Arena-based AST vs Pointer-based Go AST

**Go**: Each `LmkAst` node is a heap-allocated pointer (`*LmkAst`). Child
references, parent pointers, and namespace membership are raw pointers.
Node identity is pointer equality.

**Rust**: All AST nodes live in an `AstArena` (backed by `Vec<AstNode>`)
behind `Arc<RwLock<AstArena>>`. All references are `NodeId` (`usize` index).
Node identity is numeric index, not pointer.

**Consequence**: Any data read from the arena must be cloned before the
`RwLockReadGuard` is dropped. This adds unavoidable `.clone()` calls
throughout the resolver and emitter. The Go version had no such constraint
because raw pointers have no ownership semantics.

## 2. Thread Safety: Arc\<RwLock\> vs Global State

**Go**: The compiler uses global variables extensively — `__compiler`,
`statics`, `baseNamespace`, `$_savedTypes`, `$__typeCode`. There is no
thread-safety mechanism (single-threaded assumed).

**Rust**: All mutable state is encapsulated in struct fields. The AST arena
is wrapped in `Arc<RwLock<>>` to support potential parallel processing.
Type metadata is stored in `HashMap` fields on `LmkAstResolver` and
`LmkEmitter` rather than in module-level globals.

**Consequence**: The Rust version is thread-safe by construction. Parallel
namespace resolution is feasible (though not yet implemented). The Go version
would require significant refactoring to support concurrency.

## 3. Diagnostic System vs PrintCompilerError

**Go**: Errors are printed via `config.PrintError()`, `config.PrintWarning()`,
and `config.PrintDebug()` — global functions that immediately write to stderr.
Panics are caught with `defer`/`recover`.

**Rust**: Errors are collected as `Diagnostic` structs in a `Vec<Diagnostic>`
attached to the resolver or returned via `Result<(), Vec<Diagnostic>>`.
Structured fields: `code`, `domain`, `message`, `span`.

**Consequence**: The Rust version supports batched error reporting,
programmatic error inspection, and IDE integration. The Go version is limited
to console output.

## 4. Type Metadata Management

**Go**: `LmkTypeMetadata` is allocated with `lmk_type_init()` using a
package-level `$__typeCode` counter. Types are interned in a global
`$_savedTypes` hash table. The type code is used as a unique integer
identifier for runtime type checking.

**Rust**: `LmkTypeMetadata` is stored in two `HashMap` fields on
`LmkAstResolver`: `type_metadata_map` (keyed by `u64` code) and
`type_alias_map` (keyed by `String` alias). The code counter is a field
on the resolver.

**Consequence**: There is no global state. Multiple resolver instances
can coexist with independent type ID spaces. The dual-map design enables
lookup by both code and alias.

## 5. ImportGraph and URI Resolution

**Go**: Import URIs are resolved ad-hoc during parsing. Cycle detection is
done inline.

**Rust**: A dedicated `ImportGraph` struct with DFS cycle detection is
implemented. URI classification (`std:`, `self:`, `dependency:`,
relative) is handled by `classify_uri()`.

**Consequence**: The Rust version has formally correct cycle detection
with full chain reporting. The URI resolution supports more schemes and
is testable in isolation.

## 6. Async Pipeline

**Go**: The pipeline is synchronous. Parser, resolver, and emitter run
sequentially.

**Rust**: The `run_frontend()` function returns a `Future` and uses
`JoinSet` for concurrent lexing. Pipeline stages (`lex_stage`,
`parse_stage`, `bind_stage`, `typecheck_stage`) are named as separate
functions to clarify ordering.

**Consequence**: The Rust pipeline infrastructure supports async
concurrency, though the actual binding and typechecking stages are
currently pass-through (handled by the resolver).

## 7. Expression & Type System Representation

**Go**: Uses `interface{}` (Go's `any`) for the AST value field. Type
assertions are used throughout to extract specific data. Operator and
expression types are integer constants.

**Rust**: Uses `AstValue` enum with typed variants (`Expression(Box<LmkExpression>)`,
`Function(Box<LmkFunction>)`, etc.). Operator is a dedicated `AstOp` enum.

**Consequence**: Exhaustive pattern matching ensures all cases are handled
at compile time. No runtime type assertions. The Rust version catches
unhandled AST kinds at compile time rather than at runtime.

## 8. Emitter: Three-Buffer Pattern

**Go**: `LmkEmissionPair` has `header`, `content`, `filename` fields.
The `filename` field is regularly repurposed as a third "extra" buffer
for forwarding method declarations between emission stages.

**Rust**: `EmissionData` has `header_contents`, `body_contents`, `filename`
fields matching the Go triple. The repurposing of `filename` as an extra
buffer is preserved for compatibility.

**Consequence**: The three-buffer pattern is architecturally unusual but
matches the Go emitter's data flow. Future cleanups could introduce a
separate `extra` field.

## 9. Built-in Type Typedefs

**Go**: `lmk_emit_class()` emits `typedef` directly into the header for
16 built-in types (`any`, `boolean`, `byte`, `int16`, `int32`, `int64`,
`int128`, `uint16`, `uint32`, `uint64`, `uint128`, `float32`, `float64`,
`float128`, `fn`, `ByteArray`).

**Rust**: `emit_builtin_typedef()` handles the same 16 types plus
`Ref<T>` pointer typedef.

**Consequence**: The built-in type list is identical. `Ref<T>` support
is added.

## 10. SymbolType Enum Variants

**Go**: The C AST had `ASTSymbol_Constructor` as a distinct symbol type.

**Rust**: `SymbolType` has `ClassFunction` instead of `Constructor`.
Constructor detection is implicit (function with matching class name)
rather than an explicit tag.

**Consequence**: The Rust version avoids an unnecessary variant.
Constructor-specific code in the emitter uses `ClassFunction` or
heuristic checks instead.

## Summary

| Concern | Go | Rust |
|---------|----|------|
| Memory management | GC (raw pointers) | Arena (Arc+RwLock) |
| Thread safety | None (global state) | Full (encapsulated) |
| Error reporting | stderr (immediate) | Vec\<Diagnostic\> (batched) |
| Type representation | `interface{}` | Tagged enum |
| Pipeline | Sequential sync | Async-capable |
| Cycle detection | Ad-hoc inline | Formal DFS |
| Emitter | Three-buffer + globals | Three-buffer + struct |

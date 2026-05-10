# Known Defect Register v1 (Compiler Frontend)

## Parser / namespace

1. **Type alias parser stub**
   - Location: `/home/runner/work/compiler/compiler/compiler/parser/namespace.go`
   - Symbol: `parseTypeAlias`
   - Impact: top-level type alias grammar is declared but not implemented.

2. **Import cycle diagnostic lacks full import chain**
   - Location: `/home/runner/work/compiler/compiler/compiler/parser/namespace.go`
   - Impact: cycle detection errors are emitted, but diagnostics do not include a complete import stack.

## Frontend pipeline / determinism

3. **Hidden process termination paths**
   - Location: `/home/runner/work/compiler/compiler/config/*`, parser helpers calling `config.Print*` fatal paths.
   - Impact: deep utility paths can terminate process, making test-harness embedding difficult.

4. **Checksum caching disabled**
   - Location: `/home/runner/work/compiler/compiler/compiler/parser/parser.go`
   - Impact: incremental skip behavior exists but checksum persistence is intentionally commented out.

## Attribute track

5. **Attribute AST exists, parser/bind/check incomplete**
   - Location: `/home/runner/work/compiler/compiler/compiler/parser/ast.go` and parser declaration dispatch paths
   - Impact: language surface indicates attributes, but end-to-end legality and contract validation are incomplete.

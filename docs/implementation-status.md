# Landmark implementation milestones

Use this checklist alongside the native build guide. It tracks the compiler and runtime work needed before expanding the standard library. Earlier compiler versions provide design context. Executable programs in the current syntax define the regression baseline.

| Order | Area | Evidence required |
| --- | --- | --- |
| 1 | Access and mutation | Reject private reads, writes, construction, invalid borrows and cross-module access at either execution stage. Preserve valid owner methods, imports and closures. |
| 2 | Generic contracts | Check concrete nested arguments, substitutions and overlapping implementations. |
| 3 | Operator resolution | Inherit each requirement once, select conversions by destination, diagnose contradictions and ambiguous mappings. |
| 4 | Shared semantics and staging | Exercise the same typed operations in the evaluator and emitted C. Check reflection, mutation, branch quotas and traces. |
| 5 | Memory and destruction | Bound temporary and task storage, preserve escapes, clean up on all exits and measure retained memory under load. |
| 6 | Errors | Provide recoverable failures, typed results, trace information and predictable cleanup for ordinary and task functions. |
| 7 | Reflection | Describe concrete declarations, base relationships, variants, members, layout and attributes. |
| 8 | Concurrency | Test structured cancellation, joins, deadlines, bounded parallel work and safe communication. |
| 9 | Tooling | Verify diagnostics, dependency management, reproducible builds, SDK compatibility and CI. |
| 10 | Library readiness | Exercise the foundations in standard-library code and example applications. |

## 1. Access and mutation

Access is lexical. An ordinary function gets its own privileges. A closure retains the surrounding method’s owner. A borrowed object grants the same access as a value of its type.

- `__library__` permits access across modules in one resolved package source tree. The SDK and each installed dependency have separate identities. Member restrictions still apply.
- `internal` restricts a declaration to its namespace and combines with member visibility. An import alias preserves the restriction.
- `exclusive` permits access within the owner in the declaring namespace, including its implementation blocks. An extension in another namespace cannot make itself a friend.
- `classified` permits owner methods, including extensions, to access the member. There is no class inheritance syntax in the current grammar.
- Public and unmarked members keep their existing visibility. A `final` field can be initialized during construction. Assignment and borrowing it as mutable storage are rejected.
- A final class can implement bases. Additional inherent methods must be in its declaring module.

The `visibility_and_mutation` fixture checks positive and negative examples. The standard string iterator now initializes its private fields through `Iterator::from`.

## 2. Generic contracts

Each implementation binds a receiver pattern to one instantiated base. A declaration such as `impl Iterable[T] for List` ties the element type to the same parameter on both sides. A specialized implementation on `List[int]` leaves other lists unaffected. Filters can refer to subsequent parameters. Both equality and exclusion filters check nested type arguments after alias expansion.

The compiler checks a base requirement against the implementing method’s own parameter scope, including receiver permissions and callback shapes. It rejects overlapping implementations even when one spells a type through an alias. The `concrete_generic_contracts` and `module_identity_and_base_contracts` fixtures cover these checks.

## 3. Operator traits

Place `#operator("token")` on a base requirement. An implementation inherits it by satisfying that exact method signature. The implementation can repeat the same attribute. A contradictory spelling is an error. Unrelated overloads remain ordinary methods. Standalone operator methods also work.

| Spelling | Standard requirement or method | Protocol |
| --- | --- | --- |
| `-` (unary) | `Negatable.negate` | Receiver only |
| `!` | Standalone | Returns boolean |
| `as` | `Into[T].into` | Select by exact destination type |
| `+`, `-`, `*`, `/`, `%` | `Evaluatable[T]` methods `add`, `subtract`, `multiply`, `divide`, `remainder` | Receiver and operand |
| `/~`, `&`, `\|`, `^`, `<<`, `>>` | Standalone | Receiver and operand |
| `>`, `<`, `==` | `Comparable.greater`, `lesser`, `equals` | Returns boolean |
| `>=`, `<=`, `!=` | Standalone | Returns boolean |
| `=`, `+=`, `-=`, `*=`, `/=`, `%=` | `Assignable[T]` methods `assignInline`, `assignAdd`, `assignSubtract`, `assignMultiply`, `assignDivide`, `assignRemainder` | Mutable receiver and operand |
| `[]`, `[]=` | `IndexedCollection[K,V].get`, `set` | A setter adds the replacement and requires a mutable receiver |

Short-circuit boolean operations, construction, borrowing and suspension are compiler operations. They cannot be overloaded. Compound indexing evaluates the receiver and key once, reads the element, evaluates the right operand and calls the setter. The `inherited_operators` fixture compares staged and native execution.

## 4. Shared semantics and staging

The resolver selects a concrete declaration, substitutions, parameter types, receiver mode and result in `src/semantic/calls.rs`. It does this before running a method or emitting an invocation. Both stages use the same concrete layout and type registry. The generated C header checks each layout against the native C compiler.

The evaluator uses evaluation-local identities for arrays, callbacks and storage. Array copies share their elements. A callback snapshots its captures and later calls share that snapshot. A pointer into the evaluator cannot be emitted in C. Zero references can cross the boundary. Dynamic array requests are bounded independently of the existing call and back-edge budget. Staged errors include the chain of functions being evaluated.

Use `tests/fixtures/parity.lmk` to exercise table generation, static generic constructors, omitted fields, projections, callback captures, consistent type IDs and declaration layouts at all four optimization levels.

## 5. Storage and deterministic cleanup

[Lifetime arenas](lifetimes.md) describes the ABI 7 calling convention and ownership rules. The compiler emits typed dependencies between linked arenas on returns, captures and stores. The runtime reference counts whole lifetimes and combines mutually dependent groups.

- Use `Context::activeLifetimes()` and `Context::reservedBytes()` to check retention. Set `LMK_ARENA_SIZE=1024` to exercise growth and `LMK_ARENA_STATS=1` for a shutdown report.
- A declared owner implementing `Droppable` receives one lexical cleanup, interleaved with explicit defers in reverse order. The outer method runs before owned fields, then fields run in reverse declaration order. Only the active variant contributes payload cleanup. Returning a named local or initializing a new owner directly from it transfers the obligation. An explicit drop disarms the implicit one.
- Arguments, captures and reference handles do not acquire a lexical drop just by being passed. Deleting an owned box runs its value destructor. Moving it transfers this obligation. Final arena release runs outstanding box destructors once.
- Cancellation is masked while a cleanup runs, including when it awaits another task. The application drains global owners in a resumable finalizer after ordinary work and the exit hook.

The native fixtures `reclamation.lmk` and `destruction.lmk` exercise recursive records, cycles, escaping cells, task results, ordering, loop exits, boxed moves, explicit drops, staged evaluation and cancellation. The runtime’s `tests/regions.c` exercises growth, interior pointers, cyclic lifetime groups and parked work.

## 6. Recoverable failures

Use `raise(problem)` for a value implementing `RuntimeError`. The standard library normalizes its code, message and trace into an `Error`. A failed call unwinds local cleanup in the current task. `panic` remains fatal.

- `try(expression)` and `try(work, arguments...)` return `Result[T, Error]`. Match `Okay(value)` or `Err(problem)`. Void success uses `Unit`.
- `catch(work, handler, arguments...)` returns true if the handler accepts the failure. A successful operation returns false. A handler returning false propagates the same error to the next enclosing boundary.
- `try(await job)` handles a failed producer. Task cancellation still propagates. Use `await job.outcome(__local)` to observe cancellation.
- The evaluator catches explicit raises only. Traps, compiler diagnostics and calls that require a running scheduler cannot be recovered this way.

See `tests/fixtures/errors.lmk` for ordinary, staged and asynchronous cases.

## 7. Reflection

`TypeInfo::of[T](__local)` describes a concrete specialization. The evaluator and native backend use the same field order, alignment, padding, instantiated base names, method signatures and inherited operator symbols. Inspecting metadata preserves the access checks on the actual declaration.

- Iterate over `fields`, `methods`, `bases`, `variants`, `attributes`, `generics` and `arguments` using ordinary array operations. Method signatures omit the receiver, which has its own presence and mutability flags.
- Use `TypeInfo::lookup(__local, id)` for a program-local ID obtained from `typeof` or a descriptor. Unknown IDs produce `None`. A staged lookup sees the IDs registered up to that point in compilation. Runtime lookup sees the emitted specialization set. Never persist these numbers across builds.
- A variant tag selects the active union member. Its distinct type ID describes the payload struct, including its marker and alignment. Payload type names appear in `TypeVariant.payload` and in the payload descriptor's `arguments`.
- The runtime's C metadata table includes method names and annotations. Calling arbitrary specialized functions through an erased C function pointer would violate their calling conventions, so the method frame remains empty.

See `tests/fixtures/reflection.lmk` for static queries, runtime lookup and checks against concrete layout.

## 8. Concurrency

Ordinary functions can produce a `Task[T]`. Waiting with `await` parks the current task. A handle can have several observers. Cancelling one waiter leaves a shared producer running. Use an explicit ownership boundary when cancellation should stop the producer as well.

```landmark
fn doubled(value:int):int { return value * 2; }

fn example():int {
    let group = TaskGroup[int]::new(__local, 2);
    defer group.close();
    group.spawn(__local, fn():int { return await parallel(__local, doubled, 10); });
    group.spawn(__local, fn():int { return 22; });
    let values = await group.all(__local).timeout(__local, 1000);
    return values[0] + values[1];
}
```

1. Use `CancellationSource::new(__local)` and give observers its `token()`. Bind a task with `task.withCancellation(token)`. The first `source.cancel()` requests cancellation of every live binding. A later binding sees the request immediately. Use `token.checkpoint()` to propagate an existing request into the caller. Completion unlinks a binding.
2. A task group submits jobs in FIFO order and starts at most its positive limit. Queued jobs have handles but no coroutine stacks. Use `TaskGroup[Unit]` for void work. Submit children before calling exactly one of `all(__local)` or `race(__local)`. Keep the join handle and await it.
3. `all(__local)` waits for all children and preserves submission order. The first non-success in submission order propagates after the drain. `race(__local)` needs at least one child. Its first completion wins, including cancellation or failure. The group cancels the others and drains their cleanup. Cancelling the join does the same, including before its first scheduler turn. Call `group.cancel()` to request cancellation directly. Register `defer group.close()` to drain children on every parent exit. This idempotent close also cancels children when the parent is cancelled during the drain.
4. `timeout(__local, milliseconds)` and `deadline(__local, monotonicMilliseconds() + delay)` own the target. The losing timer or target is cancelled. The timer winning raises `ETIMEDOUT` after cleanup, so a deadline bounds the request time, not the time spent finishing cleanup. Use `try(await timed)` to inspect this failure. Explicitly cancel independently spawned dependencies that only one child owns, for example with `defer timer.cancel()`.
5. `Mutex[T]::new(__local, value).withLock(work)` lends each callback a scoped exclusive guard. `RwLock[T]` issues separate read and write guards. Nonblocking acquisition returns an option that owns the guard. A suspended owner retains the lock. Cancellation removes queued waiters, and lexical cleanup releases the permit even when the callback raises. The mutex is nonrecursive.
6. Use `parallel(__local, work, input)` for a named, single-input calculation on libuv's worker pool. The compiler checks a separate body without globals, captures, callbacks, user-defined calls or scheduler operations. Scalar input and output are copied by value. Only `AtomicInt` and `IntChannel` may be shared as inputs. References, aggregate results and ordinary task handles cannot cross the boundary. Loop checkpoints observe cancellation. The owner publishes completion only after libuv returns the work request.
7. `AtomicInt` supports load, store, compare-exchange and fetch-add. A bounded `IntChannel` offers `trySend`, `receiveOr`, `tryReceive` and `close`. A closed channel rejects writes and drains queued values. Use `receiveOr` inside a worker where the result must be scalar. Polling in a tight loop can starve the worker pool. Prefer small jobs and explicit joins.

8. `Thread::start` accepts a named entry with zero or one input. It launches an independent scheduler on a dedicated OS thread and returns a joining task. The emitter checks nested input and output fields before generating the erased callback. Module bindings and drop guards are thread-local. Blocking `IntChannel.send` and `IntChannel.receive` park an individual task until a peer transfers a value, closes the channel or cancels the wait.

See `tests/fixtures/groups.lmk`, `tests/fixtures/threads.lmk` and `tests/fixtures/workers.lmk`. The runtime keeps coroutine control blocks on their owner loop. Only the copied worker input, private output and synchronized payloads are accessible from worker threads.

## 9. Diagnostics, packages and builds

- A lowering failure reports its source line, caret and enclosing locations. Independent top-level bodies can produce separate diagnostics. A parse failure or invalid declaration graph can stop compilation earlier. Generated C uses line directives to map statements back to Landmark source.
- `lmc add` accepts Git repositories, named Git releases and live local paths. `lmc get DIR` installs a snapshot, and `--from=MIRROR` restores local releases. Numeric version codes are optional. Use `lmc update [NAME ...]` to advance compatible releases. See the [package guide](../../std/README.md#installing-packages).
- Git-backed dependencies use immutable commits. The lock records the source fingerprint, a declaration fingerprint, and SHA-256 digests of the manifest and source tree for each dependency edge. Older numeric locks still verify. `lmc get --locked` restores without changing selections. Add `--offline` to forbid fetches. Builds and the language server only read installed packages. The resolver preserves separate versions, namespace identities and exports in a shared graph.
- `lmc publish` creates a local version tag from committed package files. Only `--push` publishes the tag to the configured Git server. The optional `LMK_REGISTRY` prefix maps package names to Git repositories.
- The SDK checks the package's compiler version range and compares `std/abi.version` and `runtime/include/lmk/abi.h` with the compiler's SDK ABI. Generated headers assert that ABI again in C. Change all three in the same release when changing layouts or calling conventions.
- Every invocation rebuilds the semantic graph. The package object and runtime archive have separate fingerprints covering relevant generated sources, headers, compiler identity, flags, platform and artifact bytes. The driver serializes writers sharing an output directory and links each invocation. Corrupt or stale artifacts are rebuilt.
- CI runs the native suite and sanitized runtime tests on Linux and macOS. The SDK job needs access to the companion runtime and standard-library repositories. For private checkouts configure a read-only `LANDMARK_SDK_READ` secret.

## 10. Library readiness

Run the commands in [Native builds](native-build.md). To exercise a clean installation, set `LMK_LIB` to a fresh directory and install `compiler/tests/fixtures/server` with `lmc get --path=compiler/test compiler/tests/fixtures/server`. The fixture supplies the example's versioned transitive import. Use a copy of the project if the installed server package has different contents.

The example checks `List[int]` indexing and compound updates in both stages, enum reflection, a task group, a worker calculation, math, string operations, callbacks, argument handling, transparent references and repeated awaits. Run all four optimization levels under both sanitizers, check unchanged output across a rebuild and link the generated C against the independent Meson archive. The native integration suite also includes cancellation, TCP, UDP, file, pipe, DNS, timer and error cases.

A passing matrix covers the exercised programs on the tested host. It cannot prove that every future program is free of undefined behavior. Preserve a regression fixture for each additional issue before expanding the library.

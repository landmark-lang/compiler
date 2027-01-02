# Building Landmark programs against the native runtime

The acceptance target is `compiler/test`. A successful run starts through the runtime's scheduler, executes the Landmark program, passes its internal checks and exits with status zero. It must also preserve its output when rebuilt with unchanged sources, when optimized and when linked to a separately built copy of the same runtime.

See [Implementation milestones](implementation-status.md) for current language rules, reflection, cancellation, worker isolation, lockfiles and regression fixtures.

See [Calling C from Landmark](c-interop.md) for header-checked imports, unsafe call scopes and native package inputs.

## Setting up an installed compiler

For a prebuilt compiler, download the archive for your platform from [GitHub Releases](https://github.com/landmark-lang/compiler/releases). Compare its SHA-256 digest with the matching line in `SHA256SUMS` and extract it into a writable directory. Run `./bin/lmc doctor` from that directory, or `.\bin\lmc.exe doctor` on Windows.

The Cargo package is `landmark-frontend`. Its executable is `lmc` (`lmc.exe` on Windows). For a published release, run these commands from any directory.

```sh
cargo install --locked landmark-frontend
lmc doctor
```

To install a local compiler checkout, run `cargo install --locked --path .` in the compiler directory, then run `lmc doctor`. Cargo installs the compiler. Doctor downloads the SDK separately.

By default, `lmc` uses the directory above its own `bin/` as the SDK root. With the usual Cargo layout this is `~/.cargo`. A custom Cargo installation prefix works the same way. If Cargo's bin directory is missing from your command path, run `~/.cargo/bin/lmc doctor` or use the executable's full path under your chosen prefix.

To keep the SDK separate from Cargo, run `lmc doctor --home "$HOME/.landmark"` on Unix and reopen the terminal. Cargo continues to manage the compiler in its original location. For a manual installation, place the executable in a writable installation's `bin/` directory and run `./bin/lmc doctor`.

`--home <absolute-directory>` takes precedence over `LMK_HOME`, followed by the legacy `LMK_ROOT` and the installation containing the compiler. The default package cache follows the selected SDK root. A custom `LMK_LIB` stays in place. With a separate SDK root, keep the compiler itself on your command path.

| Location | Purpose |
| --- | --- |
| `bin/` | Programs installed by `lmc install` and the compiler when using the default layout |
| `std/` | Standard library from the stable branch of `landmark-lang/stdlib` |
| `runtime/` | C sources, headers, license and available bundled libuv archive from the stable branch of `landmark-lang/runtime` |
| `lib/` | Package cache, overridden by an absolute `LMK_LIB` |

The first install needs Git and network access. Repeating the command reuses installed sources. It checks the SDK ABI, prints the C driver version and effective target, and compiles and links a temporary hosted application without executing it. Set `CC` to one compiler executable or wrapper. Otherwise the driver looks for `cc`, `clang`, then `gcc`. The hosted toolchain also needs `ar`, pthreads and a compatible libuv. A failed check returns a nonzero status. The command does not install system packages.

| Command | Effect |
| --- | --- |
| `lmc doctor --check` | Run offline diagnostics using temporary build files. Leave the SDK and profiles unchanged. |
| `lmc doctor --update` | Check the two stable branches and stage changed components. Test the replacement SDK before switching directories. |
| `lmc doctor --no-env` | Set up the SDK without editing user settings. Can be combined with `--update`. |
| `lmc doctor --home "/opt/landmark" --shell zsh` | Select a writable SDK directory and a shell explicitly. |

Each installed component has a `.lmc-sdk.json` receipt with its source commit and SHA-256 content digest. An update refuses to replace modified files. Existing source checkouts, symlinks and other nonempty directories without a receipt remain externally managed. Use a separate empty SDK root to keep a development checkout and a managed installation side by side. Project dependencies and their `lmk.lock` files remain independent of SDK updates.

Setup sets `LMK_HOME`, `LMK_LIB` and adds the SDK's `bin` directory to the current user's search path. Restart the terminal and editor to inherit the settings. On Windows, setup uses PowerShell to set user environment variables. On Unix, the default shell comes from `SHELL`. The command maintains a single marked block in the selected startup files.

| Shell | Startup files |
| --- | --- |
| zsh | `.zshrc` under `ZDOTDIR` or the home directory |
| Bash | `.bashrc` and the first existing login profile among `.bash_profile`, `.bash_login` and `.profile`, defaulting to `.profile` |
| sh | `.profile` |
| fish | `fish/conf.d/landmark.fish` under `XDG_CONFIG_HOME` or `~/.config` |

## Creating a compiler release

In GitHub Actions, open **Build and release Landmark compiler** and select **Run workflow** on `stable`. Leave the checkbox clear for a build with downloadable artifacts. Select **Create the version tag and GitHub release** to publish after all six builds succeed. The workflow reads the version from `Cargo.toml` and creates the tag on the commit it built. For example, version `0.1.1` produces `v0.1.1`. Pushing a matching version tag also starts a release.

Each native job builds `lmc` with the committed Cargo lockfile and runs `lmc version`. The release contains x64 and ARM64 archives for Linux with glibc, macOS and Windows, plus `SHA256SUMS`. Each archive contains the compiler in `bin/` and its license. The workflow leaves existing releases and tags on other commits untouched. Publishing the Rust crate is a separate operation.

## Creating a package

Run `lmc new hello` or `lmc new --app hello` to create an application with `src/main.lmk`. Run `lmc new --lib math` to create a library with an exported function in `src/lib.lmk`. You can also select the kind with `--type app` or `--type library`. The last directory component supplies the package name. An existing directory is never overwritten.

Both templates include a `.gitignore` for build output, temporary files, local environment settings, logs and editor state. Git can still track `config.json`, `lmk.lock`, source files and environment templates such as `.env.example`.

Run `lmc build --debug` inside the new directory. The application produces `build/debug/hello`. The library produces `build/debug/libmath.a` and `build/debug/math.lmk.h`.

## Choosing a prelude

The default `"prelude": "hosted"` loads `std/std.lmk`. Set `"prelude": "core"` in a package's `config.json` to load `std/core.lmk` instead. Each dependency chooses its own prelude. This controls implicit imports. Explicit imports can still bring in hosted services.

A core library can be built with just the core modules, SDK ABI files, runtime headers and a host C toolchain. Static library creation skips compiling the runtime. The final executable still supplies the runtime for allocation, scheduling, traps and other services. The core prelude does not by itself produce freestanding machine code.

### Target selection

Hosted builds query the predefined macros of `CC`. The selected target determines `Target::os()`, `Target::arch()` and `Target::freestanding()`, conditional manifests, provider paths and native cache keys. The editor uses its host target without invoking the toolchain. See [platform dependencies](../../std/README.md#target-specific-dependencies) for the manifest schema and [inline assembly](../../std/README.md#inline-assembly) for architecture-specific code.

`lmc get` locks the active graph. Use `lmc get --freestanding=aarch64-linux` when switching to the freestanding graph. `lmc remove` edits unconditional declarations and those matching the selected target, leaving inactive variants intact. It accepts the same target flag.

### Freestanding executable profile

Run `lmc build --freestanding=aarch64-linux --debug -O0` in an application package. Install Zig on PATH for its cross compiler and linker. The tested toolchain is Zig 0.16.0. Use `"prelude": "core"` for a package that needs only core declarations. Selecting the target leaves the prelude unchanged. Generated headers and C live under `build/freestanding/aarch64-linux/debug/generated/`. The executable is its sibling named after the package. Omit `--debug` for the release directory.

The target produces a static Linux ARM64 ELF executable. Linux supplies the initial stack, zeroed static storage and an exit system call. The [target header](../src/emitter/freestanding.h) provides checked indexing, literal text, memory helpers and trap handling. The generated `_start` calls the program's zero-argument `fn main()` once. Normal return exits with status 0. An explicit panic, bounds failure or checked arithmetic trap exits with status 101. This image has no hosted startup objects, libc, libuv, arena allocator, scheduler or reflection table. It requires the Linux process ABI.

Use scalar integers up to 64 bits, booleans, plain records, enums, direct functions, loops and inline `Option` and `Result` values. The [example](../tests/fixtures/freestanding.lmk) borrows a slice of a fixed array and returns a record. Array literals must occur in the entry function outside loops. Each literal has its own static storage. A returned slice can still reference that storage. Runtime allocation, materializing staged arrays, tasks, handle types, closures, deferred cleanup, error unwinding, C imports and hosted native services are unavailable. Target diagnostics follow reachable specializations even at `-O0`. The compiler checks unused concrete helpers separately. Foreign calls in hosted builds still require an unsafe Landmark boundary.

This switch is for `build` only. Hosted sanitizers, installation, library builds and `lmc test` use the regular target. The [image verification script](../tests/freestanding.py) builds against a reduced SDK containing the core modules and ABI stamps, checks the ELF headers and unresolved symbols, and runs success, overflow and bounds cases at two optimization levels. It also verifies rejection of unsupported services.

```sh
export LMK_HOME="$PWD"
# On Linux ARM64
python3 compiler/tests/freestanding.py
# Or on an ARM64 Docker host with this image already installed
python3 compiler/tests/freestanding.py --docker debian:bookworm-slim
```

## Run package tests

Run `lmc test` from a package directory or a subdirectory. Pass `--path=<directory>` to select another package. The command discovers `tests/**/*.lmk`, `src/test.lmk` and `src/**/*_test.lmk` in sorted order. Hidden entries, symlinks and nested packages are skipped. Use `--list` to print the selected files without building. Keep shared helpers in ordinary source modules under `src/` and import them through `self:`.

For example, place the following in `tests/arithmetic.lmk`.

```landmark
import "std:test";

#test
fn addition() {
    expect(21 * 2 == 42, "double");
}

#test
fn timer() {
    await sleep(__local, 1);
}
```

Each file supplies either safe top-level `#test` functions with no parameters, type parameters or result, or a single manual `fn main()`. The compiler generates a `TestSuite` entry point in memory for annotated functions, preserving source locations. A raised error fails its case and the suite continues. A trap ends that file's process. Other files still run. Missing tests, compilation errors and nonzero exits make the command fail.

Each file runs in its own process with the package root as working directory, including for library packages. Debug is the default. Use `--release`, `--debug`, `-O0` through `-O3` and `--sanitize` as needed. The test build uses a separate `build/test/debug` or `build/test/release` directory and never replaces the normal executable, library or production build checksums.

## Format Landmark sources

Run `lmc fmt` from a package or one of its subdirectories to format the package's `src/` and `tests/` trees. Within the standard library, the command finds the root containing `std.lmk`. You can also pass individual files or directories. For example, from the directory containing `compiler/` and `bin/` run

```sh
bin/lmc fmt --check --path=compiler/test
bin/lmc fmt compiler/test/src/main.lmk
bin/lmc fmt --path=compiler/test
bin/lmc fmt std
```

The CLI uses the same formatter as VS Code with four spaces per indentation level. It preserves comments, literal spelling and line endings. Formatting operates on UTF-8 source without loading the SDK, resolving imports, or running `comptime`.

- `--check` prints the paths that would change and leaves files untouched. It exits with status 0 when clean and 1 when changes are needed or a file cannot be formatted. Invalid options return 2.
- `--path=<dir>` selects a directory and also serves as the base for relative targets. With no enclosing package, a directory containing loose sources can be formatted directly. Pass `.` to explicitly select the current tree.
- Directory scans include `.lmk` and `.landmark` files and skip hidden entries, symlinks, nested packages, `build`, `dist`, `out`, `target`, `vendor` and `node_modules`.
- The command checks every selected source before writing. Lexical diagnostics and unmatched delimiters stop formatting. Only changed files are replaced, one at a time, with their original permissions.

## Optional TLS provider

Applications that reach a native call from `std:net/tls` compile the runtime TLS adapter and link `libssl` and `libcrypto`. Importing the module alone adds no TLS dependency. Install OpenSSL 3 development headers and libraries. On Linux the compiler uses system search paths by default. On macOS it checks the Homebrew `openssl@3` prefix for the selected architecture. Set `LMK_OPENSSL` to an absolute installation prefix containing `include/openssl` and `lib` or `lib64` to override discovery. The dynamic loader must also be able to find the libraries when the program runs.

The native TLS regression test uses the `openssl` command to create a temporary self-signed certificate. Run `cargo test --test native -- --ignored tls_streams` from the compiler directory. The test uses loopback sockets and removes its credentials on completion.

## Optional HTTP/2 provider

Using `HttpServer.startDual` selects the runtime HTTP/2 adapter and links libnghttp2 1.64 or later. Ordinary `start` calls use the HTTP/1 codec alone. Install development headers and the matching library. The default search uses Homebrew's `libnghttp2` prefix on macOS and the system compiler paths elsewhere. Set `LMK_NGHTTP2` to an absolute prefix containing `include/nghttp2` and `lib` or `lib64` to override it.

Run `cargo test --test native -- --ignored http_protocols reuse_port_listeners` to exercise both server modes. The dual-protocol fixture uses Node.js with its built-in HTTP/2 client and a temporary identity generated with the OpenSSL CLI. The HTTP/1 fixture deliberately uses a missing nghttp2 prefix to check that it remains optional.

## Reproduce the build

For the frontend alone, run `cargo test --locked --workspace` from the compiler checkout. This suite works without a Landmark SDK. The native documentation tests read `std/README.md` from the selected SDK when they run. For example, set `LMK_HOME` to the installation directory and run `cargo test --locked --test native -- --ignored standard_library_examples` to compile and run the examples.

Start in the directory containing `compiler/`, `std/`, `runtime/`, `lib/` and `bin/`. Use a Rust toolchain with Cargo, a GNU C17 compiler with Clang-compatible extensions, `ar`, pthreads and libuv. Use Meson and Ninja for the independent runtime check. Verified hosts include macOS on Apple silicon and Debian Linux ARM64. The bundled libuv archive targets macOS ARM64. Elsewhere provide a compatible libuv via `LMK_LIBUV` or the system linker search path. `CC` selects the compiler executable. Set `LMK_HOME` to the absolute installation directory so the compiler and editor use the same SDK. The CLI also accepts `LMK_ROOT` as a legacy fallback.

1. Restore the example dependencies before running the full suite. With an empty package cache, CI runs `cargo build --locked` and `target/debug/lmc get --path=test tests/fixtures/server` from `compiler/`. This installs the local `server` fixture, fetches the Git dependency and writes `test/lmk.lock`. The native example test copies the manifest and lockfile together so each build verifies the same dependencies.
2. Run the frontend and SDK tests, then install the compiler into the sibling `bin/` directory. The native tests require the SDK and are skipped by plain `cargo test`.

```sh
export LMK_HOME="$PWD"
(cd compiler && cargo test --locked -- --include-ignored && ./build.sh)
```

3. Build and execute the example with both sanitizers. The small arena forces additional allocation boundaries. The quoted arguments exercise spaces, UTF-8 and an empty argument.

```sh
bin/lmc build --path=compiler/test --debug -O0 --sanitize
LMK_ARENA_SIZE=1024 compiler/test/build/debug/nemesys_test 'a b' '🗺' ''
```

Expected standard output includes the path used to launch the program and a blank line for the empty argument.

```text
Str is "Hello🗺   from Landmark!".
Yeah bro
compiler/test/build/debug/nemesys_test
a b
🗺

Ho hish h
JoJo. Konno Dio-sama desu?
33
380000
```

4. Rebuild at every optimization level. Require the same output except for the executable path, zero status and no sanitizer diagnostics. Check the generated C after each build because the profiles share `dist/`.

```sh
set -e
for level in 0 1 2 3
do
    bin/lmc build --path=compiler/test --release "-O$level" --sanitize
    LMK_ARENA_SIZE=1024 compiler/test/build/release/nemesys_test 'a b' '🗺' ''
    clang -std=gnu17 -Wall -Wextra -Werror -I runtime/include \
        -fsyntax-only compiler/test/dist/nemesys_test.lmk.c
done
bin/lmc build --path=compiler/test --release -O3
compiler/test/build/release/nemesys_test 'a b' '🗺' ''
```

5. Verify the native contract independently. This link command uses the bundled Apple silicon libuv. On other targets adjust the libuv and system libraries to match `compiler/src/runtime/mod.rs`.

```sh
rt_build=$(mktemp -d)
meson setup "$rt_build" runtime -Db_sanitize=address,undefined -Db_lundef=false
meson compile -C "$rt_build"
meson test -C "$rt_build" --print-errorlogs
clang -std=gnu17 -Wall -Wextra -Werror -I runtime/include \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    compiler/test/dist/nemesys_test.lmk.c "$rt_build/liblmk_rt.a" \
    runtime/lib/libuv.a -pthread -lm -o "$rt_build/standalone"
"$rt_build/standalone" 'a b' '🗺' ''
```

## Implementation sequence and review findings

The current Rust grammar, standard library and example define the source language. The older C emitter and allocation tracker in `.old.compiler` and the Go build and resolver in `.tmp` provide useful examples of responsibilities. Copying their calling conventions or spelling would break current source. Follow these steps in order when extending the compiler.

| Step | Finding and implementation | Acceptance check |
| --- | --- | --- |
| 1. Resolve the package graph | An import could lose its version or disappear from a fresh arena when a checksum matched. Resolve names, version codes, exact bare versions or SemVer requirements, and distributions before emission. Preserve version identity in import paths and cache keys. Build the full AST for each invocation and keep the root ID separate from import order. See `src/config`, `src/parser/namespace.rs` and `src/build` under `compiler/`. | Build twice without edits. Reject missing, undeclared or conflicting dependencies. Write checksums only on success. |
| 2. Preserve source structure | The frontend lost argument expressions, attributes and portions of implementations. Keep type operands, generic arguments, `ref`, tuple fields, function types, declarations and bodies in the AST. Preserve Unicode and numeric separators. Index declarations and inherited operators in `src/resolver/symbols.rs`. | Parse the entire test and standard-library graph. Reject bad arities and conflicting operators. |
| 3. Establish the native boundary | Replace generated runtime placeholders with `runtime/include/lmk/values.h` and the runtime sources. The runtime owns C `main`, arguments, scheduler and teardown. Generated code defines `void lmk_main(lmk_Environment *env)`, registers metadata, initializes globals and invokes the Landmark entry point. Hook adapters bridge `onPanic` and `onExit`. | Launch with zero and multiple user arguments. Preserve `argv[0]`. Check normal termination and controlled failure. |
| 4. Fix storage before exposing addresses | Sanitizers exposed misaligned runtime storage and invalid reads around foreign allocations. Align both chunk headers and payloads, register live ranges, and leave libuv's allocator under libuv control. Keep addresses stable while a program can retain aliases. | Run `runtime/tests/values.c` and the small-arena example. Invalid ranges must fail validation before a load. |
| 5. Resolve types and evaluate constants | Run the arena pass in `src/optimizer.rs` after symbol indexing. Resolve concrete aliases, arguments, constraints and overloads per specialization during typed lowering. Evaluate required compile-time expressions at every level. | Check the same answers at every level, validate diagnostics and inspect emitted signatures for erased arguments. |
| 6. Lower data and calls | Emit forward declarations, concrete layouts and prototypes followed by bodies. Use by-value classes and tuples, a tag and payload union for enums, pointer receivers for methods, and typed function pointers with an environment for callbacks. Captures snapshot visible values. Check writable places, indices, callback initialization, integer arithmetic and exhaustive matches. | Run `tests/fixtures/values.lmk` through `tests/native.rs`. Its successful output is `130`. The negative cases require controlled diagnostics or runtime failures. |
| 7. Bind the standard library | Compile ordinary Landmark implementations from `std/`. Reserve `#native("symbol")` for a runtime C function and `#intrinsic("operation")` for typed compiler lowering in the standard library. Examples include strings, arrays, references, arguments and console output. Regex uses POSIX extended expressions. Invalid patterns fail validation and embedded NULs are rejected. | Exercise Unicode append, trim, removal, iteration, lists, array get/set, regex validation and matching. Compare exact output including whitespace. |
| 8. Assemble and link | Emit one package header and C translation unit in `dist/`. Compile the runtime with matching flags into `build/<profile>/native/liblmk_rt.a`. Hash runtime sources, headers, compiler command and architecture for reuse. Link the package object before the runtime and libuv. Propagate native tool failures. | Repeat step 5 of the build instructions. A native tool error must fail the build even if an old executable still exists. |

Library builds accept `src/lib.lmk` or the older `src/test.lmk` entry. The build produces a package header and `lib<name>.a`. Exported functions use `lm_export_<name>`. Link the runtime and libuv in the consuming program and call `lm_init_<package>()` once before relying on package globals. Functions using runtime storage require a live runtime. The library integration test compiles a separate C client, statically checks the reference signature and round-trips both a stack address and `NULL`.

## Operators and attributes

Use `#operator("token")` on a method or its base declaration. A method implementing an annotated base method inherits the mapping. A method name alone does not declare an operator. Lookup uses the receiver type, spelling and total arity including `this`. Primitive operations have built-in lowering when no overload applies.

```landmark
class Pair {
    public value: int;
}

impl Pair {
    #operator("+")
    public fn plus(this, other: Pair): Pair {
        return Pair { value: this.value + other.value };
    }
}
```

| Expression | Attribute on method | Parameters and standard mapping |
| --- | --- | --- |
| `-x`, `!x` | `#operator("-")`, `#operator("!")` | `this`. Negatable.negate handles minus. Logical negation returns boolean. |
| `x + y`, `x - y` | `#operator("+")`, `#operator("-")` | `this, other`. Evaluatable.add and subtract. |
| `x * y`, `x / y`, `x % y` | `#operator("*")`, `#operator("/")`, `#operator("%")` | Evaluatable.multiply, divide and remainder. Integer division truncates toward zero. |
| `x /~ y` | `#operator("/~")` | Floor division. `-7 /~ 3` yields `-3`. Two slashes start a comment. |
| `x == y`, `x != y` | `#operator("==")`, `#operator("!=")` | Comparable.equals supplies equality. Inequality has its own mapping. |
| `x < y`, `x > y` | `#operator("<")`, `#operator(">")` | Comparable.lesser and greater. |
| `x <= y`, `x >= y` | `#operator("<=")`, `#operator(">=")` | Direct methods. All comparisons require a boolean result. |
| `x & y`, `x \| y`, `x ^ y` | `#operator("&")`, `#operator("\|")`, `#operator("^")` | Binary bitwise operations. |
| `x << y`, `x >> y` | `#operator("<<")`, `#operator(">>")` | Integer shifts check the count against the operand width. |
| `x[i]`, `x[i] = v` | `#operator("[]")`, `#operator("[]=")` | IndexedCollection.get takes `this, index`. Its set method takes `mut this, index, value`. |
| `x = y` | `#operator("=")` | Assignable.assignInline takes `mut this, other`. |
| `x += y`, `x -= y` | `#operator("+=")`, `#operator("-=")` | Assignable.assignAdd and assignSubtract require `mut this`. |
| `x *= y`, `x /= y`, `x %= y` | `#operator("*=")`, `#operator("/=")`, `#operator("%=")` | Assignable.assignMultiply, assignDivide and assignRemainder require `mut this`. |
| `x as T` | `#operator("as")` | Into.into takes `this`. The compiler checks the result against the target type. |

The compiler reserves short-circuit `&&` and `||`, direct assignment `:=`, `await`, `ref`, `is`, `sizeof`, `typeof`, `typename`, calls, grouping, member access `.`, static lookup `::` and tuple access `.$0` etc. The precedence table is in `src/parser/binding_power.rs`. From tightest to loosest it orders postfix access, reflection prefixes, other prefixes, products, sums, shifts, bitwise AND/XOR/OR, comparisons and casts, equality, logical AND, logical OR and assignment. Assignment is right associative.

## Tasks and suspension

Ordinary functions can return a `Task[T]` handle. The caller chooses when to use `await`. No function modifier propagates through callers. The standard library defines these operations in `std/async/task.lmk`. The compiler imports them through `std/std.lmk`.

```landmark
fn incrementLater(ctx: Context, value: int): Task[int] {
    return spawn(ctx, fn(): int {
        await sleep(__local, 1);
        return value + 1;
    });
}

fn main() {
    let a = incrementLater(__local, 40);
    let b = incrementLater(__local, 41);
    let total = await a + await b;
    if total != 83 || await a != 41 { panic("Unexpected task result"); }
    Console::printLine(total as string);
}
```

Both calls enqueue work before either wait. The output is `83`. The second wait on `a` reads its saved result. A task result can itself be another task, in which case each `await` unwraps one level.

| Expression | Behavior |
| --- | --- |
| `spawn(__local, work)` | Schedule a zero-argument function or closure. A return type of `T` gives `Task[T]`. A void callback gives `Task[Unit]`. |
| `sleep(__local, ms)` | Schedule a one-shot libuv timer and return `Task[Unit]`. A negative duration raises a runtime error. |
| `await handle` | Evaluate the operand once. Return a copy of its result immediately if ready, otherwise park the current continuation. This prefix keyword has the same precedence as `ref`. Use `(await handle).field` to access a result field. |
| `handle.isReady()` | Test whether a successful result is available. A zero handle reports false. Awaiting a zero handle fails. |
| `handle.cancel()` | Request cancellation once. Returns false for repeated or terminal requests. |
| `handle.isCancellationRequested()` | Test whether the producer received a request. |
| `handle.isCancelled()` | Test whether the producer finished cancellation cleanup. |
| `handle.isCompleted()` | Test for success, failure or cancellation. |
| `await handle.outcome(__local)` | Observe `Completed(T)`, `Failed(Error)` or `Cancelled` without propagating the producer’s failure or cancellation. |
| `yieldNow()` | Offer another runnable task a turn. Generated loops also check the scheduler's execution budget on every iteration. |
| `Promise[T]` | Generic alias of `Task[T]` with identical type and ABI. |

### Runtime contract

1. The runtime schedules the entry point as a resumable task. The compiler emits a typed adapter for each spawned callback signature. The adapter copies its closure descriptor into application storage before enqueueing. Captured values are snapshots. Use an explicit reference to share mutable storage.
2. Generated `Task[T]` values are opaque `lm_Task *` handles. The underlying `lmk_Task` is a pooled scheduler record. The completion record and result survive reuse of that scheduler record. The runtime checks the requested byte width and the compiler checks the concrete result type.
3. `await` lowers to `lm_await_into` in `runtime/src/task/result.c`. A pending wait links the current producer dependency, checks for a cycle and parks the caller with `lmk_task_park`. The runtime saves the current C stack and returns control to libuv. No nested event loop or busy wait is involved.
4. The producer publishes its result through `lmk_completer_resolve`, detaches its waiters and enqueues each one on the owning scheduler. A timer uses the existing `landmark_task_sleep_scope` bridge. The last runnable task resumes its saved stack even when the queue has shrunk to one item.
5. The event loop drains scheduled work even when its handle is discarded. A cycle, unassigned callback, incompatible wait or cross-loop access fails explicitly. A plain wait propagates cancellation or I/O failure through lexical cleanup. Use `outcome(__local)` to inspect either condition or `catch` to recover from a failure. Process panics remain fatal.
6. Generated I/O classes share an opaque `lm_IO *` per live resource. A producer owns its native buffer until the completion callback. Cancelling a waiter leaves its dependencies running. Cancel an owned operation directly and await its outcome to synchronize cleanup.

### Regression checks

Run `cargo test --locked --test native task_continuations -- --ignored` inside `compiler/`. The fixture exercises two consumers, repeated waits, nested tasks, values returned by reference, a timer, a yielding sibling, CPU-loop fairness and work that completes after the entry point returns. The Meson task test separately checks 16 waiters and 300 subsequent scheduler allocations. The native timer regression checks that callback-style adapters finish in B, A, C order with both piped and redirected output.

## Allocation contexts

[Lifetime arenas](lifetimes.md) explains how to choose an allocation destination, migrate calls to ABI 7 and diagnose retained memory.

## Option and the reference ABI

`null` and `undefined` are rejected in Landmark source. Use `None` or `Some(value)` with `Option[T]`. The first variant is `None` so a zeroed option is empty. A present value may itself be a zero reference. A C null pointer, a missing AST node and an absent Landmark value have separate meanings.

```landmark
let empty: Ref[int32];
let mut value: int32 = 10;
let borrowed = ref value;
borrowed.set(12);
let owned = Ref[int32]::of(__local, value);
let before = owned.deref();
let moved = move(__local, owned);
delete(moved);
let answer = match before { Some(n) => n, None => 0, };
```

- A `Ref[T]` local, parameter, field or result uses the C representation of `T` followed by one pointer indirection. For example, `Ref[int32]` is `int32_t *`. A zero reference is `NULL`. Lifetime and type information live in runtime allocation records. The `ReferenceType` exclusion prevents nested references and references to `ByteArray`.
- `ref x` borrows addressable storage. The compiler promotes addressed bindings to runtime cells. A write through a borrow of an immutable binding fails. `new[T](__local)` allocates a zero value. `Ref[T]::of(__local, x)` and `copy(__local, x)` allocate an owned shallow copy. Copying the reference itself aliases the pointee.
- `isNull()` tests pointer equality with zero. `isValid()` checks the whole pointee range. `deref()` returns a copy in `Option[T]`. Calling `unwrap()` on `None` raises a controlled runtime error. On a reference, `unwrap()` instead erases its address to `any`. `Ref[T]::from(address)` recovers only a registered allocation base with the matching type code. Unregistered C pointers can pass through the ABI but fail managed dereference.
- `lock()` pins owned storage until the matching `unlock()`. While pinned, reference writes, moves and deletion fail. This is a lifetime guard and provides no cross-thread mutual exclusion. `move` produces a new allocation and invalidates the old aliases. `delete` invalidates owned storage. An invalidated alias can still be nonzero. A tombstone stays reserved until its arena retires.

## Compile-time evaluation and optimization

The model follows [Zig’s comptime reference](https://ziglang.org/documentation/0.15.2/#comptime) for required constant inputs, evaluation of ordinary functions with known data, specialization and branch selection. Landmark syntax, type constraints, operators and runtime boundaries govern the implementation.

```landmark
comptime fn factorial(n: int): int {
    if n <= 1 { return 1; }
    return n * factorial(n - 1);
}

fn scaled(comptime n: int, x: int): int {
    if comptime(n == 0) { return 0; }
    return x * n;
}

fn main() {
    comptime let mut k = 1;
    comptime { while k < 3 { k += 1; } }
    let mut x = 5;
    let result = scaled(k, x);
    let product = comptime(factorial(5));
    if result != 15 || product != 120 { panic("Unexpected result"); }
}
```

A `comptime fn` must be evaluated during compilation. `comptime(expr)` can also evaluate an ordinary function. A `comptime` parameter selects a specialization and disappears from its runtime parameter list. Mutable compile-time bindings can change only under known control flow. Required evaluation rejects runtime input, foreign calls, I/O, invalid arithmetic, recursion beyond 64 nested calls and exhaustion of the 1,000-call/back-edge budget per evaluation. The evaluator supports scalar and string values, tuples, homogeneous arrays, class fields, mutable receivers, nested generic aggregates, exhaustive enum matches, overloads, generic calls and deferred cleanup. Integer calculations use checked arithmetic up to signed and unsigned 128-bit widths. Compile-time storage supports local borrows, allocation, copying, mutation, locking, moving, deletion and checked dereference. The evaluator rejects references that would leave the evaluation, including those inside aggregate results. It also rejects `await` and calls that need a live scheduler.

A method may mark its immutable receiver `comptime this`. Its value participates in the specialization key and is available in staged expressions. The receiver keeps its normal C pointer slot so runtime code can still borrow it and resolve its owner. An otherwise equivalent ordinary overload handles unknown receivers. Reading a string range at compile time requires valid UTF-8 boundaries. Runtime byte copies can still split a scalar.

The standard library uses this mechanism for `string.format`. The Landmark scanner prepares a join plan for templates up to 160 UTF-8 bytes, keeping even dense brace sequences within the evaluation budget. Argument expressions and their conversions remain ordered runtime operations. A missing argument can change how a closing brace is parsed, so short argument arrays use the same scanner with the actual array length. When half the package specialization budget has been used, the compiler prefers the equivalent runtime `#stringify` overload for strings.

Keep a temporary pointer and all of its uses in one evaluated function or block. Return its value when crossing into runtime code. The compiler stores cell indices during interpretation and never emits a compiler-process address.

| Level | Extra work beyond required evaluation |
| --- | --- |
| `-O0` | Preserve runtime expressions and compile C at level zero. |
| `-O1` | Fold eligible integer and boolean literal expressions. |
| `-O2` | Also fold finite floating-point results, drop constant runtime branches after checking both arms, omit unused private declarations, inline scalar identities and direct field getters and reuse the trace frame’s task pointer at safe checkpoints. |
| `-O3` | Also mark eligible internal functions inline and compile C at level three. |

At `-O2` and above, an immutable parameterless getter that returns exactly one receiver field can read the field directly at the call site. The result must have the field's exact type and be numeric, boolean, a string or an array. The expression produces a value, so callers cannot assign through a getter. String and array descriptors borrow existing storage. Returning, storing or capturing them still applies the normal lifetime barriers at the escape site. Temporary receivers keep their cleanup. Scalar identity functions can also omit their frames. The compiler retains ordinary frames for unsafe bodies, exports, closures, worker entries and functions that validate a `Context`. Optimized checkpoints read cancellation and propagation flags again after each call. Cleanup and error handling follow the same paths as a debug build.

The hosted runtime uses native stack switching on supported ARM64 and System V x86-64 targets. Foreign code shares the thread's signal mask. For per-task signal masks, build with `LMK_USE_UCONTEXT=1` on a platform providing the system context API. Changing this option invalidates the native build cache. Rebuild all SDK ABI 7 packages and native components together.

## Modules, generics and base checks

Use `import "self:left" as l;` and `import "self:right" as r;` when modules declare overlapping names. A declaration such as `let item: l::Item = l::make();` keeps the type tied to its module. The resolver distinguishes global storage and concrete layouts. Base implementations must supply matching signatures, including receiver mutability, callback parameters and generic base substitutions. A failed generic candidate can be skipped when a different overload matches.

## Verification boundaries

- The hosted test matrix passed on macOS ARM64 and Debian Linux ARM64. The native scheduler uses AddressSanitizer fiber hooks. The optional system fallback can produce a Linux sanitizer warning about incomplete support for `makecontext` and `swapcontext`. Native Windows execution is unverified.
- Task stacks are fixed at 256 KiB. Suspended tasks retain their submission arenas. Use the lifetime counters to measure retention. Cross-loop task transfer is unsupported.
- The compile-time interpreter enforces Landmark rules for the operations above. Host pointers, scheduler operations, foreign calls and compiler references escaping an evaluation remain outside its supported model. The tests exercise a subset of possible language programs.
- The runtime and generated C are tested together. Clean sanitizer runs cover the exercised paths and cannot prove the absence of undefined behavior for all inputs.

## Landmark cryptography

The standard library implements its crypto algorithms in Landmark. Standalone crypto and collection programs require no native digest provider. The compiler emits volatile stores for explicit array erasure to preserve writes through optimization. The OS entropy path continues to use libuv. Applications using TLS separately select the existing TLS adapter.

Run `cargo test --test native -- --ignored crypto_helpers crypto_interoperability crypto_block_boundaries documented_crypto_examples sodium_algorithms slh_dsa_signature` for the fixed vectors and authentication checks. The suite includes fixed libsodium and OpenSSL interoperability vectors. Neither tool is needed to run the fixtures. The complete SLH-DSA signing vector runs at -O3. The password fixture includes the full 64 MiB work profile at -O3. The fixture also exercises a smaller deterministic matrix at both optimization levels.

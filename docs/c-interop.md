# Calling C from Landmark

Use a top-level `unsafe foreign fn` for each imported C function. The declaration gives the compiler the Landmark signature and identifies the C header. A call requires an `unsafe` block or an `unsafe fn`. A safe wrapper should enforce every precondition its callers can violate.

## A first call

This complete program calls the host C library. It needs no extra linker settings.

```landmark
/// Count bytes before the first NUL. The input must contain no embedded NULs.
#header("string.h")
#symbol("strlen")
#cSize("return")
unsafe foreign fn cLength(text: string): uint;

/// Demonstrate a call with a known, NUL-free literal.
fn main() {
    unsafe {
        let n = cLength("A🌊");
        Console::printLine("UTF-8 bytes = {0}".format(__local, [n]));
    }
}
```

The output is `UTF-8 bytes = 5`. For ordinary Landmark strings use `byteLength()` directly.

- `#header("name.h")` names the declaring C header. It uses the C compiler's include search, including the package's `c.includeDirs`. Use a path such as `vendor/codec.h` with no absolute prefix or parent components.
- `#symbol("c_name")` overrides the default C symbol, which is the Landmark function name. The symbol must be a C identifier.
- `#cSize("bytes, return")` maps the named `uint` parameters and/or return slot to `size_t`. Specify only the slots that actually use that type. A value that cannot fit in `size_t` traps before the call.
- `#cMutable("output, scratch")` names one or more distinct `Array[byte]` parameters that C may write. The generated call checks the entire nonempty span for writable storage. C must honor its length and avoid unsynchronized aliasing. Mutating the storage is visible through all aliases, even when an array binding itself is immutable.

End each foreign declaration with a semicolon. Give it a concrete, fixed signature. Generic, exported, staged and body-bearing foreign declarations are rejected. Two bindings to the same symbol must agree on the C signature. The compiler checks types and unsafe scopes during semantic analysis. For each emitted binding, the host C compiler checks the exact function pointer type against the header in a separate translation unit. Include the same header in the C implementation to catch disagreement between the header and the definition. A mismatched binary still violates the contract.

## Ownership and call boundaries

Use an unsafe function when its caller has obligations that the signature cannot express. For example, this wrapper accepts only live handles from a matching allocator.

```landmark
/// Release an allocation returned by the C allocator.
#header("stdlib.h")
unsafe foreign fn free(value: any);

/// The caller transfers sole ownership of a malloc-compatible allocation.
/// No alias may be used after this call.
unsafe fn release(value: any) {
    free(value);
}
```

An unsafe block introduces a lexical scope. Its locals and deferred actions follow ordinary Landmark scope rules. Permission ends at the closing brace. A nested closure needs its own unsafe block. Neither unsafe nor foreign functions can be stored as ordinary callbacks. An implementation must match its base method's safety qualifier. A destructor can use an explicit unsafe block for cleanup.

The programmer owns C allocation, release, aliasing, null checks, access synchronization and error handling. Pair every acquisition with its matching release, usually with `defer` immediately after checking success. C-owned handles are never automatically freed by Landmark. Never pass an arena address to C `free` or a C allocation to Landmark `delete`. An unsafe block keeps ordinary Landmark type checking, arena accounting and lexical cleanup. It does not create a new arena or extend a borrow.

Landmark skips speculative folding in unsafe bodies and does not request inlining of unsafe functions. The host C compiler still applies its selected optimization level. Unsafe calls and blocks cannot execute during `comptime`. Isolated worker restrictions still apply. The call runs synchronously on the calling thread. It can block the event loop, and cancellation cannot interrupt arbitrary C. Return normally across the boundary. Use a C adapter to translate errors to status values and handle them in Landmark. Keep exceptions, nonlocal jumps and asynchronous callbacks inside their own runtime.

## ABI contract

| Landmark | C | Contract |
| --- | --- | --- |
| No return type | `void` | No result value |
| `boolean`, `byte` | `bool`, `uint8_t` | Passed by value |
| `int`, `uint` | `int64_t`, `uint64_t` | Use `#cSize` where the header specifies `size_t` |
| `int16` through `int64`, unsigned equivalents | `int16_t` through `int64_t`, unsigned equivalents | Match the declared C type, including signedness |
| `int128`, `uint128` | `__int128`, `unsigned __int128` | Requires host support |
| `float32`, `float64` | `float`, `double` | Passed by value |
| `any`, `ByteArray` | `void *`, `uint8_t *` | Opaque address. Copies alias the same resource. Check the provider's ownership rules |
| `Ref[T]` argument | `T *` | Scalar pointee only. The default reference passes NULL. A nonempty reference must point to live writable storage for one element |
| `string` argument | `const char *` | A temporary NUL-terminated copy. Embedded NULs trap. Valid only through the call |
| `Array[byte]` argument | `const uint8_t *, size_t` | Expands to two arguments in this order. Bytes may contain zero. An empty span may have a null data pointer |
| `Array[byte]` named in `#cMutable` | `uint8_t *, size_t` | The same borrowed pointer and byte count with write access for this call only |

C must never retain, release or resize borrowed Landmark storage. Respect const qualifiers and the supplied byte count. A returned C pointer needs an explicit ownership contract. Use `any` for a provider handle and a small C shim for typed pointers, variadic functions, macros, struct layouts, callbacks and other unsupported signatures. The ABI check cannot verify bounds, resource ownership or what a C function does with its arguments. Building and running packages with native code requires trusting their C sources and libraries.

## Package setup

The [counter example](../examples/ffi/src/main.lmk) passes a byte span to [counter.c](../examples/ffi/src/counter.c), writes the result through a checked reference, and releases a C-owned handle on scope exit. Its [manifest](../examples/ffi/config.json) declares the source and include directory. From the SDK root run

```sh
export LMK_HOME="$PWD"
bin/lmc build --path=compiler/examples/ffi --debug --sanitize -O3
compiler/examples/ffi/build/debug/ffi_demo
```

The expected output is `Count = 2`. A package using an additional prebuilt library might declare

```json
{
  "name": "consumer",
  "type": "app",
  "c": {
    "sources": ["src/wrapper.c"],
    "includeDirs": ["src", "src/vendor/include"],
    "libraryDirs": ["src/vendor/lib"],
    "libraries": ["vendor"]
  }
}
```

Every list is optional. Relative paths start at the package root. The root project can also supply absolute include and library directories and absolute library files. The compiler passes individual arguments to the toolchain and accepts library names without `-l`, a prefix or an extension. Keep distributed sources, headers and library files under `src` so installation and lock verification include them. Imported packages supply their own C configuration. Include paths are local to a package. Library search paths apply at the final link. Shared libraries must also be discoverable by the host loader at runtime.

For an exact link mode use `{"kind":"static","name":"codec"}` or `{"kind":"dynamic","path":"src/vendor/lib/libcodec.so.2"}` as an item in `c.libraries`. Supply one of `name` and `path`. Exact names search that package's `libraryDirs` before querying the driver for the platform filename. Local shared libraries add an absolute loader path on Unix. A static library build still leaves the final link to its consumer.

The optional top-level `targets` array selects inputs by `os`, `arch` and `freestanding`. The compiler appends matching entries to the unconditional lists in declaration order. [The language guide](../../std/README.md#target-specific-dependencies) gives a complete manifest.

GNU `asm(template : outputs : inputs : clobbers);` statements use the same unsafe permission as C imports. The frontend checks operands and quotes string literals. The backend emits volatile assembly into the current function with no runtime adapter. See the [inline assembly example](../../std/README.md#inline-assembly).

Package sources and adapters rebuild on each build to pick up header edits. Generated Landmark objects and the runtime retain their caches. Static library archives include the package's compiled C objects and adapters. External consumers supply any additional linked libraries and the Landmark runtime when the exported functions use runtime services.

The editor checks declarations and call permissions without running native tools. Run `lmc build` to check the C headers and linker. For the integration suite run `cargo test --locked --test native c_interop -- --ignored` from the compiler directory with `LMK_HOME` set to the SDK root.

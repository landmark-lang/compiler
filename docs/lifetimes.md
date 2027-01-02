# Lifetime arenas in Landmark

SDK ABI 7 uses reference counting at the lifetime level. A lifetime owns a linked list of non-moving arena blocks. Every allocation in those blocks shares the same storage lifetime. Copying a `Ref[T]` copies one C pointer. Ordinary objects have no individual reference count and no collector scans user data.

The compiler identifies borrowed parameters and locals by declaration within each function. Taking `ref item.value` gives `item` stable arena storage. Another function can use a stack local named `item` without paying for that borrow. Shadowed declarations with the same name in a single function receive conservative treatment. Closures snapshot captured values in their own arena, and module bindings keep their static placement.

## Choosing a destination

A function that provides dynamically allocated storage takes a `Context` argument. `Lifetime` is an alias. Pass a literal or a named context at the call site. The first context parameter also selects the default destination for compiler-created storage in that function, including array literals, addressable cells, conversions and captures. Without one, the compiler uses the current function's lazy local arena. A receiver can explicitly choose its own storage.

| Expression | Owner | Typical use |
| --- | --- | --- |
| `__local` | The function evaluating the argument | Scratch space for a call or a task awaited in this function |
| `__object` | The receiver's arena, or the caller's destination for a by-value receiver on its stack | Growing a collection in an instance method |
| `__static` | The current event loop until global cleanup | Loop-wide data |
| `lifetime request;` | The declaring block, plus any escaping owners | One iteration, request or transaction |

```landmark
fn make(ctx: Context, value: int): Ref[int] {
    return copy(ctx, value);
}

fn main() {
    let mut i = 0;
    while i < 100 {
        lifetime request;
        let p = make(request, i);
        let result = spawn(request, fn(): int {
            await sleep(__local, 1);
            return p.deref().unwrap();
        });
        if await result != i { panic("unexpected result"); }
        i += 1;
    }
}
```

The call to `make` allocates in the current iteration's arena. The task handle, inline capture and result use the same arena. The timer uses the callback's private local context. On each iteration the block releases its owner, including on a return, break or continue. Work still in flight keeps its storage until publication and cleanup finish.

## Shared snapshots

A `SharedRef[T]` holds a local arena lease on an immutable shared region. The compiler recursively applies thread result checks to the stored value. Only top-level text and flat arrays receive special deep-copy handling. Returning or capturing a lease uses the same local lifetime barriers as other opaque handles. Passing it into a worker or dedicated thread borrows the input through completion. Returning the handle as the result of a thread is rejected because its local lease would retire before join.

Use `AtomicRef[T]` for changing a publication or `OnceLock[T]` to initialize one across loops. Each slot retains the published region independently. A reader that calls `load(ctx)` gets a new lease in its own arena. No pointer into another loop's ordinary arena enters the snapshot.

## Migrating an existing project

1. Update the runtime, compiler and standard library together. Rebuild generated C and libraries against ABI 7.
2. Choose the owner at the point where the result will be used. Thread that context through allocating factories. Use `new[T](ctx)`, `copy(ctx, value)`, `Ref[T]::of(ctx, value)`, `move(ctx, p)` and `Array[T]::ofSize(ctx, count)`.
3. Pass the context first to allocating operations, including `s.trim(ctx)`, `s.append(ctx, text)`, `TypeInfo::of[T](ctx)`, `spawn(ctx, work)`, `parallel(ctx, work, input)`, `task.outcome(ctx)`, `TaskGroup[int]::new(ctx, limit)` and `group.all(ctx)`. The receiver stays before the context in a method declaration.
4. Select contexts for I/O handles and each asynchronous operation. A server can keep a listener in a long-lived context and allocate each accept, read and write in a request context. Use `await file.close(ctx)` when completion or errors matter. Explicit socket close and cancellation remain available.
5. Replace forced collection with a scope boundary. In long-running loops, avoid accumulating allocations in one function-wide context. Measure reserved capacity and live arena counts at the same point across iterations.

## What keeps an arena alive

The lexical owner, outstanding tasks, pins and incoming lifetime dependencies each keep storage alive. The compiler generates typed barriers for returns, assignments, captures, aggregate payloads and array or box writes. A barrier identifies the backing arena of a descriptor or interior pointer through the runtime ledger. It walks the active variant of an enum and ignores scalar fields. A helper returning storage already owned by its caller's block borrows it. Saving that result in longer-lived storage installs a dependency.

A borrow inside one arena costs no ownership edge. Repeated stores between the same two arenas reuse an edge. If an edge closes a cycle, the runtime joins the mutually dependent arenas and subtracts their internal references. Each descriptor still identifies its own allocations. The group retires when the last outside owner releases it. This operation follows only explicit lifetime edges.

**Retention is coarse.** Replacing a field or deleting a box does not undo a lifetime dependency. A single escaping reference can keep a full arena or cycle alive. In particular, storing a request-owned reference in static storage can retain the request until shutdown. Allocate the specific value in the longer-lived arena when appropriate. Moving a record is shallow and preserves dependencies on its fields.

## Destruction and native boundaries

- `Ref[T]` lowers to `T *` and defaults to a null pointer. A missing Landmark value uses `Option[T]`. A zero reference, a deleted reference and a valid reference are distinguishable with `isNull()` and `isValid()`.
- `delete(p)` destroys an owned box once and invalidates its aliases. `move(ctx, p)` transfers the destructor to the destination. Tombstones retain their addresses until the entire arena retires. Neither operation compacts a block.
- Declared values implementing `Droppable` retain their lexical cleanup. Remaining owned boxes drop in reverse allocation order within each arena, while dependencies are still available. The final release then frees every linked block. Pair each `lock()` with `unlock()` because a lock pins its arena.
- Every resumable task has its own frame chain. A queued producer owns its submission arena. Once started, its scheduler pin lasts through publication. Cancellation releases registrations, and native callbacks retire their own scratch arenas after libuv stops using them. Worker threads receive copied inputs and synchronized handles. All lifetime graph changes run on the owning loop.
- A raw pointer passed to external C code has no automatic ownership outside the generated call. Native code that keeps it must retain its arena and release that ownership on the loop. Cross-loop transfers are unsupported.
- Compile-time evaluation uses symbolic arena IDs, typed cells and the same ownership operations. `owns` can inspect a staged reference. Runtime counters and native scheduling are unavailable during evaluation. A compiler address, context or live reference cannot be embedded in a runtime constant.

## Passing work to another loop

Each `Thread::start` entry runs with a private static lifetime and its own initialized globals. The compiler checks the entire layout of its input and result. A copied scalar needs no arena edge. An input containing `IntChannel` or `AtomicInt` keeps the backing arena alive through the parent submission, including while the child drains its own tasks. The child can use the synchronized payload without following changes to the parent's allocation ledger. Results cannot carry arena references back to the parent. Recoverable errors are copied before child shutdown.

## Checking retention

`ctx.objects()` and `ctx.allocatedBytes()` report live allocations and their payload bytes. `ctx.capacity()` includes all blocks, including space occupied by deleted entries. `ctx.references()` reports the group's reference count. `ctx.owns(p.unwrap())` checks an address against that particular arena.

`Context::activeLifetimes()` and `Context::reservedBytes()` cover automatic arenas on the current loop. They exclude static storage, native scratch space, stacks and allocator bookkeeping. The default first block is 12 KiB. Set `LMK_ARENA_SIZE=1024` to exercise growth and `LMK_ARENA_STATS=1` to print totals to standard error after global cleanup. A fully drained program reports `active=0 reserved=0`.

From the compiler directory, run `cargo test --locked --test native -- --include-ignored`. The fixtures in `tests/fixtures/lifetimes.lmk`, `reclamation.lmk`, `io.lmk` and `destruction.lmk` cover placement, escape, cancellation, I/O and teardown. The runtime's `tests/regions.c` also exercises deep dependency chains and cycles.

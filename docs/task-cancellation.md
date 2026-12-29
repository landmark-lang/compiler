# Cooperative task cancellation in Landmark

**Implementation guide · 25 December 2026**

A cancellation request may arrive at any time. A task becomes **cancelled** only after its execution has stopped, its cleanup has run, and the runtime has published the terminal outcome. Every copy of the task handle observes the same outcome.

**Implementation status.** The SDK implements handle cancellation, ordinary and observed waits, task chaining, deferred cleanup and libuv I/O. Sections 1–4 describe the contract and include illustrative internal designs. Section 5 covers the implemented groups, tokens and deadlines. Section 6 identifies the implementation files and the differences from the initial design.

## 1. What a Landmark program should see

Keep ordinary function signatures and the existing `await` keyword. Any function may return a `Task[T]`, pass a handle to another function or await it. Cancellation requires no `async` annotation, new keyword or mandatory token parameter.

```landmark
fn delayedValue(ctx: Context): Task[int] {
    return spawn(ctx, fn(): int {
        let timer = sleep(__local, 5000);
        defer timer.cancel();
        await timer;
        return 42;
    });
}

fn main() {
    let work = delayedValue(__local);
    await sleep(__local, 100);
    work.cancel();

    let result = await work.outcome(__local);
    match result {
        Completed(value) => Console::printLine(value as string),
        Cancelled => Console::printLine("Work cancelled"),
        Failed(err) => Console::printLine(err.message()),
    };
}
```

The producer owns its private timer, so it registers a cleanup to cancel it. This matters because cancelling a waiter leaves an independently scheduled producer running. If the timer already completed, the deferred request has no effect.

### Standard library surface

```landmark
enum TaskOutcome[type T] {
    Completed(T),
    Cancelled,
    Failed(Error),
}

final class Task[type T] {
    #native("lm_task_cancel")
    public fn cancel(this): boolean;

    #native("lm_task_ready")
    public fn isReady(this): boolean;

    #native("lm_task_cancelled")
    public fn isCancelled(this): boolean;

    #native("lm_task_cancellation_requested")
    public fn isCancellationRequested(this): boolean;

    #native("lm_task_completed")
    public fn isCompleted(this): boolean;

    #intrinsic("task_outcome")
    public fn outcome(this, ctx: Context): Task[TaskOutcome[T]];
}
```

| Operation | Contract |
| --- | --- |
| `cancel()` | Return `true` for the first accepted request. Return `false` for a repeated request or an already terminal task. Acceptance does not guarantee that cleanup has finished. |
| `isReady()` | A successful value is available. Preserve the current meaning, including successful `Unit` results. |
| `isCancellationRequested()` | A request was accepted. Keep this observable after cancellation finishes. |
| `isCancelled()` | Cleanup finished and the published outcome is `Cancelled`. |
| `isCompleted()` | The task reached any terminal state. |
| `outcome(__local)` | Return an awaitable view of the same completion record. The implementation must preserve the view when it is copied or passed to another function. |

### Two ways to wait

**Ordinary wait.** `let value = await work;` produces `T` on success. If the target was cancelled, propagate cancellation through the current task's call frames, running their defers. A failed target follows the error propagation path. An awaiting function keeps its original return type.

**Observed wait.** `let result = await work.outcome(__local);` returns `Completed(value)`, `Cancelled` or `Failed(err)`. This lets the caller recover from the target’s cancellation. If the caller itself receives a cancellation request while waiting, it still unwinds. Observing another task does not mask the caller’s own cancellation.

For `Task[Option[T]]`, a successful absence is `Completed(None)`. Cancellation is `Cancelled`. A zero `Ref[T]` can also be a valid successful result. Never use a null pointer, a zero value or `None` as a cancellation signal.

The `Promise[T]` alias inherits the same behavior. Keep invalid handles and dependency cycles as distinct diagnostics.

## 2. Runtime ownership and state transitions

The runtime already separates the long-lived `lm_Task` handle from the recyclable `lmk_Task` scheduler record. Keep the outcome on the handle. Keep the current stack, suspension registration and cleanup state on the scheduler record. A handle must remain safe to inspect after its producer's slot is reused.

```mermaid
stateDiagram-v2
    [*] --> Pending
    Pending --> Running
    Running --> Suspended
    Suspended --> Running
    Pending --> Cancelling
    Running --> Cancelling
    Suspended --> Cancelling
    Running --> Completed
    Running --> Failed
    Cancelling --> Cancelled
    Completed --> [*]
    Failed --> [*]
    Cancelled --> [*]
```

`Suspended` describes the scheduler's blocked state while the handle is still in progress. A cancelling task can also suspend during cleanup. Keep scheduling state separate from the result state.

### Proposed persistent representation

```c
typedef enum {
    LM_TASK_PENDING,
    LM_TASK_RUNNING,
    LM_TASK_CANCELLING,
    LM_TASK_COMPLETED,
    LM_TASK_CANCELLED,
    LM_TASK_FAILED
} lm_TaskState;

struct lm_Task {
    lmk_Runtime *owner;
    lmk_Task *producer, *head, *tail;
    lmk_Completer completion;
    lm_TaskWork work;
    void *capture;
    size_t width;

    lm_TaskState state;
    bool cancellationRequested;
    lmk_LandmarkError *error;
};
```

Use one owner-loop finalizer for success, cancellation and failure. The runtime already defines `lmk_CompleterCancelled`. Publish that state for cancelled work. Keep a failed task’s error alive independently of its producer. Define how native errors become Landmark `Error` values before exposing `Failed(Error)`. The current process-terminating panic path cannot by itself implement recoverable failure.

### Request and publication rules

1. Check the handle and owner loop. Initially restrict mutation to that loop. Future cross-thread requests can go through an owner-thread command queue and `uv_async_t` wakeup.
2. Reject duplicates and terminal requests. An accepted request sets the flag and transitions to `Cancelling`. Once accepted, a late successful callback cannot replace cancellation. If publication already won, preserve its outcome.
3. For queued work, skip the body on dispatch and release the capture normally. For running work, observe the request at the next checkpoint. For suspended work, use its registered cancellation action.
4. Resume through normal scheduler dispatch. Drain outstanding native access and run cleanup before publishing a terminal outcome. A yielded or already queued task must have only one runnable entry.
5. Publish once. Clear the producer link, decrement `pendingResults` once, detach all waiters, clear their dependency links and enqueue each once. Preserve queue wake references while continuations are pending.
6. Complete the scheduler record through `lmk_task_complete`. Keep the terminal outcome available to later waits and handle copies. Never free a running stack or recycle a record still reachable by a callback.

## 3. Cancellation points and suspended operations

| Checkpoint | Required action |
| --- | --- |
| Before the producer starts | Skip user code if cancellation was already requested. |
| Before parking at `await` | Check the caller's request before registering a new dependency. |
| After resuming | Check caller cancellation and target status before reading storage. |
| Loop iterations | Reuse the existing scheduler budget checks, including paths through `continue`. |
| `yieldNow()` | Check before yielding and immediately after resumption. |
| Native completion | Release the registration and deliver one terminal status. |
| Return from a potentially suspending call | Propagate unwind state before consuming the returned value or executing further effects. |
| Explicit checkpoint | Allow long computations to check cancellation and give the owner loop a chance to run. |

A CPU-bound task must occasionally yield so the owner loop can receive requests. Reading a flag alone cannot schedule another task on the same loop.

### Register one wakeup owner

Give each blocked execution a suspension descriptor. The following C sketch identifies the operation to cancel. The registration must also remain distinguishable from subsequent waits if a callback arrives late.

```c
typedef enum {
    LM_WAIT_NONE,
    LM_WAIT_TASK,
    LM_WAIT_TIMER,
    LM_WAIT_IO,
    LM_WAIT_OFFLOAD,
    LM_WAIT_COMPLETER
} lm_WaitKind;

typedef struct {
    lm_WaitKind kind;
    void *resource;
    void (*cancel)(void *resource);
} lm_Suspension;
```

Register the wakeup before parking. Normal completion and cancellation must claim the same registration exactly once. Use a registration identity or generation check to prevent stale callbacks from waking a recycled task. Keep callback storage live until the native operation no longer owns it.

### Waiting for another Landmark task

If B awaits A and B is cancelled, remove B from A's waiter list, repair the head and tail, clear B's `waitingFor` and waiter links, then enqueue B for cleanup. A and its other waiters continue normally. The waiter list has both previous and next links for constant-time removal.

If A is cancelled instead, wake all its waiters after A publishes cancellation. Each waiter follows its own ordinary or observed wait policy. Preserve cycle detection when adding dependency edges.

### Timers and native I/O

The timer adapter uses the same request registration as other I/O. Route `UV_ECANCELED` through cancellation handling. The existing `lmk_uv_timer_stop` calls `__lmk_uv_cancel_pending`, which can already schedule a wakeup through `__lmk_uv_request_finish`. Avoid enqueueing that task a second time.

Share finalization between expiry and cancellation. Stop the timer, settle the request once, release request and handle pins exactly once, and close the handle. Retain any handle memory required by the close callback.

| Operation | Cancellation action and completion boundary |
| --- | --- |
| One-shot timer | Stop and close the owned timer. Coordinate request completion with the existing wakeup path. |
| TCP read | Stop or detach the pending read. Preserve any shared stream and unrelated operations. |
| UDP receive | Stop the registered receive and detach its request without destroying a shared socket. |
| Filesystem or DNS request | Ask the native layer to cancel where supported. Retain buffers and request storage until the completion callback settles. |
| Thread-pool work | Cancel queued work where possible. Signal running workers cooperatively and wait for the after-work callback. |
| Completer | Detach the active registration and settle the completer once. A later poll must preserve the cancelled state. |

Cancellation latency includes the time needed for uninterruptible native work to stop using borrowed storage. A request to cancel never authorizes freeing a live buffer.

## 4. Compiler-generated cleanup and propagation

The emitter uses a status-aware internal ABI that writes a result only on success.

```c
typedef enum {
    LM_AWAIT_READY,
    LM_AWAIT_TARGET_CANCELLED,
    LM_AWAIT_CALLER_CANCELLED,
    LM_AWAIT_FAILED
} lm_AwaitStatus;

lm_AwaitStatus lm_await_into(lm_Task *target, void *out, size_t width);
```

A stored outcome view must identify its source handle and payload type even when its creation and wait occur in different functions. The compiler can construct the matching `TaskOutcome[T]` variant from the status and original payload. A view does not require a second scheduled producer. Preserve the cached result for all readers.

### Example cleanup sequence

A file read uses a private native buffer. The producer retains its file and publishes the returned bytes into the selected lifetime.

```landmark
fn processFile(ctx: Context, path: string): Task[int] {
    return spawn(ctx, fn(): int {
        let file = await File::open(__local, path);
        defer await file.close(__local);
        let data = await file.read(__local, 4096);
        return data.bytes(__local).size();
    });
}
```

Cancelling a waiter leaves the read in flight. File close serializes behind pending work. The final native callback releases scratch storage.

Generated loops call `lm_task_poll` before each iteration, including after a `continue`. The trace frame holds the current task across suspension. An ordinary iteration consumes one unit of its budget. Budget expiry and cancellation go through the scheduler, which also checks for cancellation on resumption. The cleanup labels below illustrate the control flow.

```c
if (lm_task_poll(frame.task)) goto cleanup_cancelled;

lm_AwaitStatus status = lm_await_into(request, &count, sizeof(count));
if (status == LM_AWAIT_FAILED) goto cleanup_failed;
if (status != LM_AWAIT_READY) goto cleanup_cancelled;
goto cleanup_success;

cleanup_cancelled:
    lm_begin_cancel_unwind();
    goto cleanup;

cleanup_failed:
    lm_begin_error_unwind();
    goto cleanup;

cleanup_success:
cleanup:
    lm_mask_cancellation();
    drain_owned_read_if_needed();
    lm_delete(buffer);
    file_close(file);
    lm_restore_cancellation();
    /* Propagate unwind state or return the successful count. */
```

Extend the compiler's existing lexical defer tracking. Emit only cleanups registered on the executed path and run them in reverse order. Handle normal return, `break`, `continue`, cancellation and recoverable errors consistently. Evaluate the return operand before cleanup on success.

Carry unwind state through every affected frame, including ordinary helpers, methods, generic specializations and callbacks. A task-local execution flag or a private generated calling convention can carry that status. A caller must check it before consuming a placeholder return value. Preserve public function signatures.

Mask cancellation while running cleanup, including cleanup that suspends. Restore the previous mask when leaving each nested cleanup scope. Prevent repeated requests from re-entering a defer. Define a cleanup-error policy and the entry task's exit status before stabilizing the ABI. Reject runtime cancellation operations during `comptime` evaluation.

## 5. Ownership, task groups and optional tokens

**Dependency** means a task needs another task's result. **Ownership** grants authority to cancel and drain work. Ordinary `spawn` keeps its independent behavior. Awaiting a task or dropping a handle does not create ownership.

### Structured task groups

```landmark
fn loadValues(ctx: Context): Task[Array[int]] {
    return spawn(ctx, fn(): Array[int] {
        let group = TaskGroup[int]::new(__local, 2);
        defer group.close();
        group.spawn(__local, fn(): int { return 20; });
        group.spawn(__local, fn(): int { return 22; });
        return await group.all(__local);
    });
}
```

The positive limit controls the number of active children. Queued jobs retain their captures without a coroutine stack. Use `TaskGroup[Unit]` for void functions. A group has a single result type. Wrap heterogeneous results in an enum if necessary.

Call `all(__local)` once for results in submission order or `race(__local)` once to keep the first terminal result and cancel the remaining children. Both stop admission. Both wait for the last child to finish cleanup. Cancelling the join requests cancellation of every unfinished child, even when the join has not started.

Register `defer group.close()` where the parent owns the group's lifetime. A normal close seals the group and drains every child. Cancellation before or during this drain also requests child cancellation. Repeated calls are safe. The close operation discards child outcomes to preserve the parent's original unwind. Observe child errors with `await` or `outcome(__local)`. Calling `cancel()` alone only requests cancellation.

### Cancellation tokens

```landmark
fn stopTogether() {
    let source = CancellationSource::new(__local);
    let token = source.token();
    let first = sleep(__local, 1000).withCancellation(token);
    let second = sleep(__local, 2000).withCancellation(token);
    source.cancel();
    await first.outcome(__local);
    await second.outcome(__local);
}
```

Only the source can issue the request. Its first `cancel()` returns true. A token lets another operation inspect `isCancellationRequested()` or call `checkpoint()` to propagate a pending request into the current task. A checkpoint respects the cleanup mask. Bind a producer with `withCancellation(token)` to interrupt a parked wait. Each producer unregisters on completion. Binding after a request cancels immediately.

### Deadlines and workers

`task.timeout(__local, milliseconds)` and `task.deadline(__local, monotonicMilliseconds() + delay)` own the producer. A timer win requests cancellation, drains cleanup and raises `ETIMEDOUT`. A producer win cancels the timer. Cancelling the wrapper drains both. A separately spawned dependency remains independent unless explicitly bound or owned.

For `parallel(__local, work, input)`, the runtime first tries to cancel queued libuv work. A running worker checks an atomic request at loop checkpoints. The loop resumes the producer through libuv's completion callback before releasing the worker buffers. No scheduler queue or Landmark arena is mutated by the worker.

## 6. Implementation order and absolute file paths

Follow one request from the handle through the owner loop to the generated return path. Paths refer to this checkout.

### 1. Persist the result

The producer publishes once and clears its scheduler pointer. The entry task reports an unhandled cancellation or error after unwinding. An accepted cancellation wins over a later native result.

- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/task/result.c`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/task/result.c>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/include/lmk/values.h`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/include/lmk/values.h>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/entry.c`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/entry.c>)

### 2. Account for suspension

A blocked task has one active waiter link or one native request. The native callback keeps ownership until it finishes. A runnable task already has a queue entry.

- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/include/lmk/const.h`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/include/lmk/const.h>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/task/runtime.c`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/task/runtime.c>)

### 3. Emit checkpoints

Loop entry, explicit yields and returns from ordinary functions and callbacks check task state. The task owns the cleanup mask across suspensions.

- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/function.rs`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/function.rs>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/calls.rs`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/calls.rs>)

### 4. Drain native operations

Timers, reads, accepts, signals and watchers can be detached. Filesystem and DNS operations retain request storage through the callback. A write already handed to the OS can finish after cancellation. Its effects may remain visible.

- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/io/libuv.c`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/io/libuv.c>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/io/objects.c`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/io/objects.c>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/mem/lifetime.c`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/mem/lifetime.c>)

### 5. Preserve typed outcomes

Ordinary await copies only a ready value. Each observed wait uses the compiler-generated variant layout. This preserves padding, typed payloads and nested outcome views. A view does not start a producer.

- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/expression.rs`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/expression.rs>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/types.rs`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/types.rs>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/enums.rs`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/enums.rs>)

### 6. Propagate through cleanup

The first recoverable failure survives subsequent cleanup failures. A failed await in cleanup stops that expression and allows the other defers to run. Entry failure terminates with a nonzero status. Runtime waits are unavailable at compile time.

- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/mod.rs`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/mod.rs>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/optimizer.rs`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/optimizer.rs>)

### 7. Expose the public API

Use ordinary functions returning typed tasks. Native I/O errors expose the libuv name through Error.code(). A process panic remains fatal.

- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/std/async/task.lmk`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/std/async/task.lmk>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/std/lmk/result.lmk`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/std/lmk/result.lmk>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/std/io/io.lmk`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/std/io/io.lmk>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/std/lmk/env.lmk`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/std/lmk/env.lmk>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/std/std.lmk`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/std/std.lmk>)

### 8. Keep structured cancellation optional

Groups, tokens, mutexes and deadlines share the event loop. Isolated worker cancellation uses the same task handle and resumes only through the owner loop.

- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/std/async/group.lmk`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/std/async/group.lmk>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/std/async/worker.lmk`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/std/async/worker.lmk>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/task/coordination.c`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/task/coordination.c>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/task/worker.c`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/src/task/worker.c>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/worker.rs`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/src/emitter/worker.rs>)

### 9. Exercise the scheduler and generated programs

Run the compiler native fixtures and the Meson tests with address and undefined behavior sanitizers. The I/O test owns its temporary directory, sockets and pseudo-terminal.

- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/tests/native.rs`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/tests/native.rs>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/tests/fixtures/tasks.lmk`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/tests/fixtures/tasks.lmk>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/tests/fixtures/groups.lmk`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/tests/fixtures/groups.lmk>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/tests/fixtures/workers.lmk`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/tests/fixtures/workers.lmk>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/tests/fixtures/io.lmk`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/compiler/tests/fixtures/io.lmk>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/tests/tasks.c`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/tests/tasks.c>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/tests/io.c`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/tests/io.c>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/tests/io.py`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/tests/io.py>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/tests/timers.py`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/tests/timers.py>)
- [`/Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/meson.build`](</Users/the-infinite/Projects/Nemesys LLC/Landmark/runtime/meson.build>)

## 7. Regression checklist

- Cancel before dispatch, after yielding, during a loop, inside a nested helper and while parked. Repeat through aliases and after every terminal outcome.
- Cancel one waiter and preserve the producer and other waiters. Cancel the producer and check ordinary waits, observed waits, chained callbacks and late observers after scheduler slot reuse.
- Verify completed payloads, including absent options, zero references and Unit. Distinguish cancellation from a native error and ensure catch receives the original code.
- Check reverse cleanup order and exactly-once execution. Allow cleanup to suspend. Exercise failure inside a deferred expression and verify its remaining operands never run.
- Race requests against native completion. Check that a cancelled accept or read leaves its socket reusable. Check for leaked pins, duplicate wakeups, unfinished results and live handles that would prevent loop exit.
- Use bounded test timeouts and exercise optimized generated C. Reject runtime waits during compile-time evaluation.
- For groups and tokens, test shared sources, removal of stale subscriptions, closed admission, child cleanup and isolation of independent tasks.

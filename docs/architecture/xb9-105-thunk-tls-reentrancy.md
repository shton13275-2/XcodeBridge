# XB9-105: Reentrant per-symbol SysV entry thunks

## Scope

Introduce an immutable per-symbol binding descriptor and a generic thunk-manager entry point. Generated x64 stubs embed the descriptor address in R10 and jump to one shared SysV entry gateway. The gateway captures the live SysV argument registers and incoming stack base into a private stack snapshot, then calls a C helper that acquires a thread-local invocation context.

## TLS invocation model

Each OS thread owns a bounded pool of eight xb9_sysv_amd64_entry_context objects. The pool tracks active nesting depth. A normal call uses slot zero; a callback that recursively enters another SysV thunk on the same thread borrows the next free slot. Separate threads never share mutable capture buffers, Win64 staging frames, or return snapshots.

The entry snapshot is allocated on the assembly stack, and the first 32 bytes of that frame are reserved as Win64 shadow space for the C helper. Captured register data starts after the shadow area. The helper copies the snapshot into the borrowed TLS context, reconstructs source argument values, materializes a Win64 frame, invokes the target, and copies the raw RAX/XMM0 result into the caller's private return snapshot.

The pool is deliberately bounded. Calls deeper than eight active entry gateways receive a zero scalar result rather than reusing an occupied context. The context depth is restored after every helper invocation.

## Per-symbol thunk ownership

xb9_sysv_amd64_entry_binding is caller-owned immutable metadata. It contains the target pointer, argument classifications and locations, stack placements, signature summary, return classification, and Win64 value categories. The generated code page embeds the binding address; the binding and every referenced metadata array must outlive the generated thunk and all mapped images that may call it.

The thunk manager creates the stub in PAGE_READWRITE memory, fills the embedded binding and gateway addresses, changes the page to PAGE_EXECUTE_READ, flushes the instruction cache, and only then publishes the entry point. Destruction releases the page; the owner must first ensure no active import can still enter it.

## Validation

The Windows x64 probe creates a descriptor-bound per-symbol thunk, verifies PAGE_EXECUTE_READ protection and idempotent destruction, invokes one thunk concurrently from eight threads, and exercises a recursive Win64 callback that re-enters the same SysV entry. All paths use the shared classifier/planner/materializer/dispatcher from XB9-98 through XB9-104.

## Boundaries

This milestone adds generic manager-owned entry stubs but does not yet attach the binding descriptor arrays to xb_macho_runtime_application_result, register these thunks through the Mach-O import bridge API, or make thunk destruction wait for already-active guest calls. The binding remains caller-owned, so callers must not free it or its metadata before every mapped image is unloaded and every call has returned. Variadic calls, AVX/YMM capture, x87 returns, hidden structure returns, and cross-ABI exception propagation remain unsupported. No genuine Xcode executable or Apple runtime is loaded or run.

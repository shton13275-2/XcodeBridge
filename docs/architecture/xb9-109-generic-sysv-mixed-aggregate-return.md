# XB9-109: Generic mixed-class aggregate return translation

## Scope

Extend the descriptor-driven per-symbol SysV entry path to one concrete aggregate return shape: a 16-byte struct classified as SSE + INTEGER by SysV AMD64.

## ABI translation

The SysV side returns the aggregate in XMM0 (SSE eightbyte) and RAX (INTEGER eightbyte). A Windows x64 function returns this 16-byte user-defined aggregate indirectly through a hidden result pointer in RCX.

The call-frame materializer now has an explicit hidden-result variant. It places the caller-owned result buffer pointer in Win64 positional slot zero and shifts source arguments by one slot. The entry context owns a 16-byte aligned result buffer. After the Win64 callback returns, the gateway copies its two fields into the raw SysV result snapshot, which the assembly entry returns through XMM0 and RAX.

The existing ordinary call-frame builder remains source-compatible and uses no hidden result pointer.

## Validation

The Windows runtime-application fixture constructs the aggregate descriptor using the real classifier and signature planner, binds a no-argument function returning the aggregate, verifies root classic/chained and provider imports use the same generic thunk, calls it through a Win64 wrapper, checks both returned fields via a fingerprint, and verifies that application release frees the thunk after image unmapping.

## Limits

This is intentionally a narrow first aggregate-return case. SysV MEMORY-class hidden-result returns, INTEGER+INTEGER two-register returns, SSE+SSE non-vector UDTs, vectors, large aggregate returns, and combinations of hidden results with maximum-arity arguments remain unsupported. Xcode and Apple frameworks are not run by these fixtures. Existing TLS nesting, caller-owned immutable binding lifetime, and no-active-call-quiescence requirements remain unchanged.

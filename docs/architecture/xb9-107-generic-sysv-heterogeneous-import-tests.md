# XB9-107: Validate heterogeneous descriptor-driven imports

## Scope

Broaden the XB9-106 generic entry-thunk integration test beyond the one-pointer scalar baseline. The Windows runtime-application probe now builds source-level argument descriptors with the real classifier and signature planner, then routes them through the same application-owned import bridge.

## Coverage

- Mixed integer/floating/integer arguments: SysV GP and XMM argument registers are captured independently, rebuilt into Win64 positional RCX/XMM1/R8, and checked against the native Win64 callback result.
- Mixed SSE/INTEGER aggregate argument: the test asserts the classifier's two eightbyte classes, captures the aggregate from its live SysV register representation, and verifies that the Win64 callback receives the reconstructed aggregate through indirect/by-reference transport.
- Both cases verify that the root classic bind, root chained bind, and provider dependency import point at the same generated entry thunk, and that application release frees the thunk only after image unmapping.

## Boundaries

This is still a fixture-based Windows runtime test, not execution of Xcode or Apple frameworks. The XB9-105 eight-level TLS reentrancy limit, caller-owned immutable metadata lifetime, and requirement to prevent new calls before destruction remain. Unsupported returns, AVX/YMM, x87, variadic signatures, exception propagation, and automatic prototype discovery are unchanged.

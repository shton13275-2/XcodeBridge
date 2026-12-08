# XB9-104: Capture live SysV AMD64 entry arguments

## Scope

Add a fixed-signature entry context and an assembly entry gateway which captures all six SysV INTEGER argument registers (RDI, RSI, RDX, RCX, R8, R9), the low 128 bits of XMM0 through XMM7, and the incoming stack-argument base at original RSP+8 before entering any C helper.

The C capture helper reconstructs one contiguous byte snapshot per source argument using the XB9-98 classifier, XB9-99 register allocator, and XB9-100 stack placements. It then passes those snapshots through the XB9-102 Win64 frame materializer and XB9-103 native Win64 dispatcher.

The entry context pointer is supplied in R10. A future generated per-symbol entry stub can bind this pointer and jump to the common gateway. This milestone uses caller-owned, per-invocation contexts and is intentionally non-reentrant/non-concurrent for one context.

## Supported boundary

- Up to sixteen source arguments, each no larger than 256 bytes.
- SysV INTEGER registers and low 128-bit SSE register lanes; aggregate eightbytes can be reconstructed across independent GP and XMM banks.
- SysV stack arguments are copied from the original incoming RSP+8 using XB9-100 stack placement offsets.
- Win64 dispatch supports the default Windows x64 calling convention and the existing bounded staging-frame capacities.
- Scalar integer and scalar binary floating-point returns up to eight bytes are returned in RAX or XMM0 respectively. Both return banks are exercised by live-entry tests.
- AVX/YMM live capture, x87 returns, hidden structure returns, vectorcall, variadic AL semantics, and cross-ABI exception propagation are excluded.

## Validation

The Windows x64 probe uses assembly test callers that issue genuine SysV calls into the entry gateway. It checks mixed GP/XMM aggregate reconstruction, all six GP registers, real incoming stack arguments, Win64 callback execution, scalar return propagation, and unsupported return rejection.

## Boundaries

This is a real live-entry capture path for the bounded scalar/mixed-argument test signatures, but it is not yet wired into the Mach-O import thunk manager or generated per-symbol stubs. The context must be unique per invocation; a production thunk needs thread-safe/reentrant context allocation. It does not load or execute Xcode or Apple frameworks.

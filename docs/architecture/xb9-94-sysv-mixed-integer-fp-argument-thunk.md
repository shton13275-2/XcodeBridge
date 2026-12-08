# XB9-94: Mixed SysV integer/SSE argument thunk

## Exact prototype

This stage adds one explicit, non-variadic callback type:

`uintptr_t(uintptr_t first, double second, uintptr_t third)`

It is intentionally narrower than a general aggregate classifier. It proves a mixed INTEGER/SSE argument sequence where SysV AMD64 and Microsoft x64 select different register positions for the floating-point argument.

## Register assignment

For the SysV guest call, INTEGER and SSE argument classes use separate register sequences:

- first pointer-sized integer: RDI;
- second argument (`double`): XMM0;
- third pointer-sized integer: RSI.

For the Win64 callback, registers are selected by argument position:

- first argument: RCX;
- second argument (`double`): XMM1;
- third argument: R8.

The gateway moves RDI to RCX, XMM0 to XMM1 and RSI to R8. It reserves 40 bytes (32-byte Win64 shadow space plus 8-byte alignment padding); the integer return remains in RAX.

## Thunk manager and tests

The common dynamic W^X page manager creates a per-symbol entry embedding the Win64 callback address and jumping to the new gateway. The standalone Windows test uses two callbacks to verify independent dispatch, a compiler-generated SysV call and an explicit Win64 test wrapper which issues the guest call. It verifies argument values, callback counters, PAGE_EXECUTE_READ protection, invalid-argument rejection and released pages.

The Mach-O heterogeneous import signature registry and application callback union also accept this exact prototype. A synthetic root -> Provider -> Core application test maps it for `_root_symbol`, verifies root classic, root chained (+3) and Provider classic import slots all select the same application-owned thunk, calls it with the mixed register pattern and checks that ownership releases the thunk only after all images are unmapped.

## Boundaries

This is not a generic floating-point classifier and does not implement aggregates, vectors, variadic calls, arbitrary argument counts, x87 extended precision for mixed signatures, or cross-ABI exception/unwind translation. Mach-O prototypes still require explicit callback metadata; they are not inferred from bind records. Only synthetic test images are loaded; no genuine Xcode executable or Apple runtime is run.

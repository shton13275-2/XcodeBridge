# XB9-89: SysV pointer-binary to Win64 pointer-binary thunk

## Signature

This stage adds the exact function type:

- Guest: SysV AMD64 `uintptr_t function(uintptr_t, uintptr_t)`
- Host: Microsoft x64 `uintptr_t callback(uintptr_t, uintptr_t)`

The guest passes its first two integer/pointer-sized arguments in RDI and RSI.
The Microsoft x64 callback expects those same arguments in RCX and RDX. Both
ABIs return the pointer-sized integer in RAX.

## Generated entry and gateway

The per-symbol dynamic stub remains the existing W^X stub: it embeds the
callback address in R11, loads the shared pointer-binary gateway in R10, then
tail-jumps to the gateway.

The new gateway:
1. Copies RDI to RCX.
2. Copies RSI to RDX.
3. Reserves the 32-byte Win64 shadow/home area plus 8 bytes for call-site
   stack alignment.
4. Calls the callback through R11.
5. Restores RSP and returns RAX unchanged.

It does not modify a nonvolatile register. The fixed stack allocation is
described by Windows x64 SEH unwind metadata; language exception state is not
translated across the ABI boundary.

## Manager and registry

The dynamic thunk manager exposes pointer-binary create/destroy functions
using the same owned page descriptor and W^X allocator as the prior
signatures. Registry signature ID `POINTER_BINARY` identifies only this
exact two-argument prototype. The import registry remains explicit because
Mach-O bind metadata does not encode C prototypes.

## Validation

The Windows 2025 probe creates two separate callback thunks and:
- verifies both pages are PAGE_EXECUTE_READ;
- validates two exact-symbol registry entries with POINTER_BINARY;
- calls both generated entries from a real SysV assembly caller;
- verifies both argument values arrive in the correct order via distinct
  callback calculations and independent call counters; and
- checks invalid creation arguments and idempotent destruction.

## Boundaries

Only `uintptr_t(uintptr_t, uintptr_t)` is supported. This stage does not
support third or later arguments, stack-passed guest arguments, variadic
functions, aggregate/vector ABI rules, automatic prototype inference,
application-result ownership for this new signature, exception translation,
or complete cross-ABI unwind semantics. No genuine Xcode binary or Apple
runtime is loaded or executed.

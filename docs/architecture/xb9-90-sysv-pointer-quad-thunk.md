# XB9-90: SysV pointer-quad to Win64 pointer-quad thunk

## Signature

This stage adds the exact function type:

- Guest: SysV AMD64 `uintptr_t function(uintptr_t, uintptr_t, uintptr_t, uintptr_t)`
- Host: Microsoft x64 `uintptr_t callback(uintptr_t, uintptr_t, uintptr_t, uintptr_t)`

The SysV guest uses RDI, RSI, RDX and RCX for its first four integer/pointer
arguments. Windows x64 uses RCX, RDX, R8 and R9. Both return the pointer-sized
integer in RAX.

## Register translation

The gateway must preserve the third and fourth guest arguments before
overwriting registers that become Windows destinations:

1. Save guest RDX (argument 3) in volatile R10.
2. Move guest RCX (argument 4) to Win64 R9.
3. Move guest RDI to Win64 RCX and guest RSI to Win64 RDX.
4. Move saved argument 3 from R10 to Win64 R8.
5. Reserve the 32-byte Win64 shadow/home area plus 8 bytes for call-site
   alignment, call the configured callback through R11, then return RAX.

R10 is scratch and R11 retains the configured callback address embedded in
the generated per-symbol stub. The gateway does not alter nonvolatile
registers. Its stack allocation is described by SEH unwind metadata.

## Manager and registry

The existing W^X dynamic thunk allocator is reused. The pointer-quad manager
stores one exact callback address in each generated entry point. Registry
signature ID `POINTER_QUAD` identifies this four-argument prototype only;
the registry does not infer prototypes from Mach-O metadata.

## Validation

The Windows 2025 probe creates two callback thunks and:
- validates PAGE_EXECUTE_READ protection for both pages;
- registers each thunk under a distinct exact symbol name;
- calls them from a SysV assembly caller with four distinct argument
  patterns;
- checks each callback's result and independent call counter, detecting
  register source clobbering, argument-order errors, or target mix-ups; and
- validates invalid-argument handling and idempotent destruction.

## Boundaries

Only four pointer-sized integer arguments and one pointer-sized integer
return are supported. A fifth or later guest argument, Win64 stack-passed
arguments, variadic calls, aggregates/vectors, automatic prototype inference,
application-result ownership for this new signature, exception translation,
and full cross-ABI unwind semantics are not covered. No genuine Xcode binary
or Apple runtime is loaded or executed.

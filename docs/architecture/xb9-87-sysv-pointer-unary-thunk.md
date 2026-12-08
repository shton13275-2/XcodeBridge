# XB9-87: SysV pointer-unary to Win64 pointer-unary thunk

## Signature

This stage adds one explicit function type:

- Guest: SysV AMD64 `uintptr_t function(uintptr_t)`
- Host: Microsoft x64 `uintptr_t callback(uintptr_t)`

For this signature, the guest supplies its first integer/pointer argument in
RDI while the Windows callback expects it in RCX. Both ABIs return the
pointer-sized integer in RAX.

## Generated entry and gateway

The per-symbol generated stub is unchanged in shape: it loads the configured
callback address into R11, loads the shared gateway address into R10, then
tail-jumps to R10.

The new gateway:
1. Copies the guest argument from RDI to the Windows RCX argument register.
2. Reserves the 32-byte Windows x64 shadow/home area plus 8 bytes to preserve
   16-byte stack alignment before CALL.
3. Calls the callback through R11.
4. Restores RSP and returns the callback's RAX result unchanged.

The gateway does not modify any nonvolatile register. Its fixed stack
allocation is described by Windows x64 SEH unwind metadata. This does not
translate language exception state across ABI boundaries.

## Manager and registry

The existing W^X dynamic thunk allocator is shared by both signatures. The
new pointer-unary creator supplies the pointer-unary gateway address while
retaining the same ownership descriptor and release rules. Registry signature
ID `POINTER_UNARY` identifies this exact prototype; callers must not use it
for an arbitrary pointer or integer function with a different argument count,
return type, or aggregate layout.

## Validation

The Windows 2025 probe creates two separate pointer-unary thunks and:
- verifies both generated code pages are PAGE_EXECUTE_READ;
- validates two exact-symbol registry entries with the new signature;
- calls both generated entry points from a real SysV assembly caller;
- verifies RDI -> RCX transfer through the distinct callback results and call
  counters; and
- checks idempotent destruction and invalid creation arguments.

## Boundaries

Only one pointer-sized integer argument and one pointer-sized integer return
are supported. No additional parameters, variadic calls, aggregates, vector
types, callbacks, exception translation, or full ABI unwind interoperability
are provided. This stage does not automatically add pointer-unary thunk
ownership to the Mach-O application result; it provides the signature-specific
manager and registry primitive for subsequent integration. No genuine Xcode
binary or Apple runtime is loaded or executed.

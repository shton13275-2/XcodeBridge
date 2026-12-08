# XB9-83: Dynamic per-symbol SysV ext80 thunk manager

## Goal

XB9-82 proved one fixed-target SysV AMD64 ext80
`long double(long double)` guest entry point that called one linked
Microsoft x64 `double(double)` callback. This stage removes the fixed target
limitation for that exact signature: each imported symbol can receive its
own generated guest-ABI entry point and its own Windows callback.

## Generated entry point

Each thunk is a 23-byte x86-64 stub:

1. Load its configured Windows callback address into caller-saved R11.
2. Load the shared SysV ext80 gateway address into caller-saved R10.
3. Tail-jump to that gateway.

The gateway receives R11 as the callback selector, reads the guest ext80
argument from its 16-byte stack slot, invokes the XB9-80 conversion adapter,
and returns the converted value in x87 ST(0). It saves the Win64 nonvolatile
registers it uses and carries Windows x64 unwind annotations for its fixed
prologue.

## Memory and lifetime

- Allocate one page per thunk as PAGE_READWRITE.
- Write the complete stub before publishing its address.
- Change the page to PAGE_EXECUTE_READ, then flush the instruction cache.
- Never request a writable-and-executable protection.
- If allocation, protection, or cache flushing fails, release the page and
  return no entry point.
- Destroy the thunk only after all import slots referencing it have been
  unbound and their images have been unloaded. A live descriptor is
  move-only by convention; copying it can cause double release.

The manager uses Windows VirtualAlloc/VirtualProtect/VirtualFree and is
supported only on Windows x64. A process policy that prohibits dynamic code
may cause creation to fail. The caller must treat failure as a normal,
non-fallback result and must not bind the import to a partially created stub.

## Registry integration

The manager returns an entry point address. The existing import bridge
registry remains responsible for exact symbol matching and signature
metadata. A caller creates one thunk per callback target, records its
entry-point address in the corresponding registry entry, then binds imports.
Registry entries do not own thunk pages; the runtime/image owner must retain
and destroy the thunk descriptors in the correct unload order.

## Validation

The Windows 2025 probe:

- creates two thunks for two different Win64 callback functions;
- confirms the entry-point addresses differ;
- inspects both pages and requires PAGE_EXECUTE_READ (not RWX);
- registers two symbols and verifies that each selects its matching thunk;
- calls both generated entry points through a SysV assembly caller;
- verifies each callback's independent call counter and distinct arithmetic
  result;
- checks invalid creation arguments and idempotent destruction.

The existing XB9-80 buffer-level tests and XB9-82 fixed-target call test
remain in both relevant Windows workflows.

## Boundaries

This is still one fixed signature: SysV AMD64 ext80
`long double(long double)` to Win64 binary64 `double(double)`. It does not
cover generic prototypes, multiple arguments, variadic calls, aggregates,
vectors, callback reentrancy analysis, language exception translation, or
full cross-ABI unwind semantics. The generated stubs are synthetic runtime
fixtures. No genuine Xcode binary, Objective-C runtime, or Apple framework is
loaded or executed.

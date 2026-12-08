# XB9-97: Round-trip one mixed-class aggregate through a Win64 callback

## Scope

Add one exact callback prototype:

`struct { double floating; uintptr_t integer; } callback(struct { double floating; uintptr_t integer; })`

The guest entry uses the SysV AMD64 ABI. The callback uses the Windows x64 ABI. This stage composes the independently proven XB9-95 aggregate argument conversion and XB9-96 aggregate return conversion in one call. It is not a general aggregate classifier.

## Register and memory contract

At the SysV guest entry:

- The argument's SSE eightbyte arrives in XMM0.
- The argument's INTEGER eightbyte arrives in RDI.
- The result must be returned in XMM0 + RAX.

For the Win64 callback:

- The 16-byte aggregate argument is passed indirectly; its pointer occupies RDX because the hidden structure-return pointer is the first positional argument.
- The hidden structure-return pointer occupies RCX.
- The callback writes the 16-byte result into the caller-owned result buffer and returns the hidden pointer in RAX.

## Gateway frame

At SysV function entry RSP is 8 mod 16. Subtract 72 bytes to make the Win64 call-site RSP 16-byte aligned while reserving:

- [RSP+0, RSP+31]: Win64 shadow space.
- [RSP+32, RSP+47]: 16-byte input aggregate temporary.
- [RSP+48, RSP+63]: 16-byte result aggregate temporary.
- [RSP+64, RSP+71]: alignment padding.

Copy XMM0 and RDI into the input temporary, pass the result temporary in RCX and input temporary in RDX, then call the per-symbol callback target in R11. After return, load the result's floating field into XMM0 and integer field into RAX. Both temporaries are call-scoped and must not escape.

## Required validation

1. Two different Win64 callbacks return distinct mixed aggregates and verify both input fields.
2. Exercise both a native Win64 caller of the generated SysV entry and a SysV caller.
3. Verify exact floating bit patterns and integer values, callback dispatch counters, and no cross-target dispatch.
4. Reject null callback/output arguments before allocation.
5. Verify generated pages are PAGE_EXECUTE_READ and released to MEM_FREE.
6. Register the exact signature in the Mach-O import bridge registry and heterogeneous callback union.
7. Prove root classic, root chained (+3), and Provider classic imports share the application-owned thunk; release it only after every image is unmapped.
8. Keep the Windows callback, loader-core, and entry-feasibility CI workflows green.

## Explicit exclusions

No arbitrary aggregate layouts, nested/packed/union/vector aggregates, variadic calls, more than one aggregate argument, retained stack-backed pointers, cross-ABI exception translation, or general unwind translation. Mach-O bind records still do not carry C prototypes; callers must declare the exact signature explicitly. Tests use synthetic fixtures and do not load or execute genuine Xcode binaries or Apple runtimes.


## Return-buffer ownership detail

The result buffer is allocated by the gateway and remains valid for the full
duration of the Win64 callback. The callback's hidden-result pointer return
in RAX is not exposed to the SysV caller; after the callback returns, the
gateway reads the two result fields from its own output temporary. The input
and output buffers are disjoint, so the callback cannot overwrite its input
through the sret pointer.

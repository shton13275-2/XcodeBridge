# XB9-96: Exact mixed SSE/INTEGER aggregate return thunk

## Exact prototype

This stage adds one explicit, no-argument callback prototype returning the
same exact 16-byte type established in XB9-95:

`struct { double floating; uintptr_t integer; }`

There are no explicit input arguments. The aggregate layout remains a double
at offset 0 and a pointer-sized integer at offset 8. This keeps the test
focused on return-value classification rather than mixing argument and return
translation in one gateway.

## ABI translation

For the SysV AMD64 ABI, the aggregate is returned in two register classes:
the SSE eightbyte is returned in XMM0 and the INTEGER eightbyte is returned
in RAX.

Under the default Microsoft x64 ABI, this 16-byte user-defined aggregate is
returned indirectly. The caller supplies a result buffer through the hidden
first argument in RCX; the callee also returns that same buffer address in
RAX.

The gateway reserves a 56-byte frame. It provides the 32-byte Win64 shadow
space and a 16-byte-aligned result buffer at [RSP+32]. It passes the buffer
address in RCX, calls the per-symbol Win64 callback in R11, then moves the
buffer's first eightbyte to XMM0 and second eightbyte to RAX. The callback's
returned buffer pointer is not used as the guest result; the fields are loaded
from the known local buffer.

The Windows probe checks two distinct callbacks and both call contexts:
a compiler-generated Win64 caller invoking a SysV entry, and a SysV caller
invoking a second SysV entry. It verifies exact field values, invalid argument
handling, PAGE_EXECUTE_READ protection and release.

## Runtime integration

The explicit signature is added to the import bridge registry and
heterogeneous callback union. The application-owned test binds one callback
for the root classic import, root chained (+3) import and Provider classic
import, invokes the generated entry through a Win64 test wrapper, and verifies
that the thunk is released only after all mapped images have been unmapped.

Mach-O bind records do not include C prototypes. The exact callback signature
must be supplied explicitly by the host integration layer.

## Boundaries

This is one no-argument, 16-byte mixed aggregate return. It does not support
other aggregate layouts, aggregate arguments in the same prototype, multiple
return aggregates, aggregate returns larger than 16 bytes, vectors, variadic
functions, callbacks retaining stack-backed result storage, or cross-ABI
exception/unwind translation. Only synthetic Mach-O fixtures are loaded; no
genuine Xcode executable or Apple runtime is run.

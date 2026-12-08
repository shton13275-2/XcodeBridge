# XB9-95: Exact mixed SSE/INTEGER aggregate callback thunk

## Exact prototype

This stage adds one explicit callback prototype:

`uintptr_t(struct { double floating; uintptr_t integer; })`

The aggregate is exactly 16 bytes, with `floating` at offset 0 and
`integer` at offset 8. The integer return is identical in both ABIs and is
kept in RAX. This is one fixed signature, not a general aggregate classifier.

## ABI translation

Under SysV AMD64, the first eightbyte is class SSE and the second is class
INTEGER. For this single aggregate argument, the compiler places the first
field in XMM0 and the second in RDI.

Under the default Microsoft x64 ABI, a 16-byte aggregate is passed indirectly.
The thunk reserves a 56-byte frame: 32 bytes of Win64 shadow space, a
16-byte-aligned 16-byte temporary at [RSP+32], and 8 bytes to align the call
site. It copies XMM0 and RDI into that temporary, passes its address in RCX,
and calls the configured callback in R11. The temporary remains valid for
the duration of the callback only.

The standalone probe tests both a compiler-generated SysV call and an explicit
Win64 wrapper that constructs the SysV XMM0/RDI input pair. Two callback
targets prove per-symbol dispatch. It also checks invalid arguments,
PAGE_EXECUTE_READ protection, and page release.

## Runtime integration

The explicit signature is accepted by the import bridge registry and by the
heterogeneous callback binding. The application owns the generated thunk,
uses its address for root classic, root chained (+3), and Provider classic
imports, invokes it while all images remain mapped, then releases the thunk
only after the root and dependency images are unmapped.

Mach-O bind records still do not encode C prototypes. The callback signature
must be supplied explicitly by the host integration layer.

## Boundaries

This does not implement arbitrary aggregate layouts, aggregates with more
than two eightbytes, vectors, unions, nested or packed structures, aggregate
returns, variadic calls, C++ non-trivial objects, or exception/unwind
translation. The temporary is call-scoped and is not safe for a callback
that retains its address. Only synthetic Mach-O fixtures are loaded; no
genuine Xcode executable or Apple runtime is run.

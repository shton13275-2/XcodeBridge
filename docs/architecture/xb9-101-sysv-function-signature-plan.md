# XB9-101: SysV AMD64 function signature planner

## Scope

Compose the XB9-98 aggregate classifier, XB9-99 per-argument register allocator, and XB9-100 stack-area layout into one signature-wide plan. The caller supplies one classification for each source-level argument and an optional result classification; the planner returns all argument locations, stack placements, register-bank usage, and result locations.

A NULL result classification represents a void return.

## Argument planning

Arguments are processed in declaration order with one shared INTEGER and SSE register state. Aggregate assignment is delegated to the XB9-99 atomic allocator. If either register bank cannot satisfy an aggregate, that entire argument spills and neither bank is consumed. All stack-resident arguments are then placed by the XB9-100 layout rules. The resulting outgoing area is aligned to at least 16 bytes and to the largest stack-argument alignment required by the signature.

## Result planning

- INTEGER result eightbytes map to RAX and then RDX.
- SSE result eightbytes map to XMM0 and then XMM1.
- SSEUP chunks share the immediately preceding SSE return register; lane and 128/256-bit width are preserved.
- MEMORY-class results use a hidden result pointer in RDI. This consumes the first INTEGER argument register before source-level arguments are planned, and the same result pointer is returned in RAX.
- A NULL result classification represents void and consumes no return register.

The hidden result pointer affects only the INTEGER register bank; the independent SSE bank still begins at XMM0.

## Transactional behavior

A preflight pass validates the return classification, plans every argument using temporary local state, calculates every stack offset and the final aligned area size, and checks output capacities. Only after that pass succeeds are caller-provided argument-plan and stack-placement arrays populated. Invalid descriptors, insufficient capacity, and size overflow leave all output buffers and summary parameters untouched.

The input classification array must remain immutable during the call. Input and output memory ranges must not overlap.

## Validation

The Windows x64 workflow compiles the XB9-98, XB9-99, XB9-100, and XB9-101 modules with Clang using strict warnings as errors. Tests cover mixed INTEGER/SSE arguments, register-bank exhaustion and whole-aggregate spill, interleaved register and stack parameters, AVX YMM lanes, return classes in RAX/RDX/XMM0/XMM1, hidden sret register shifting and RAX echo, void returns, output capacity errors, and transactional rejection of malformed return classifications.

## Boundaries

This milestone produces a metadata plan only. It does not emit argument-copy instructions, synthesize a callable gateway, translate between SysV and Win64 call frames, include callee-saved register handling or Win64 shadow space, implement variadic AL bookkeeping, support x87 return conventions, or translate cross-ABI exceptions/unwind records. It does not load or execute Xcode or Apple frameworks.

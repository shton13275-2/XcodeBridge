# XB9-98: SysV AMD64 aggregate type classifier

## Scope

Introduce a reusable, descriptor-driven classifier for the SysV AMD64 eightbyte classes. The implementation is deliberately separate from the existing signature-specific call thunks: it describes how a declared C layout is classified, but does not yet allocate argument registers, rewrite calls, or generate a general-purpose gateway.

Supported descriptors are integer scalars (1/2/4/8 bytes), 64-bit pointers, binary32/binary64 values, 128-bit vectors, AVX-enabled 256-bit vectors, structures, unions, and fixed-size arrays. Nested aggregates are recursively flattened into up to four eightbytes.

## Classification rules implemented

- Integer and pointer leaves contribute \`INTEGER\`.
- Binary32/binary64 leaves contribute \`SSE\`.
- A 128-bit vector contributes \`SSE\`, \`SSEUP\`.
- An AVX-enabled 256-bit vector contributes \`SSE\`, \`SSEUP\`, \`SSEUP\`, \`SSEUP\`.
- Union alternatives merge at the same byte offset; \`INTEGER\` dominates mixed integer/SSE alternatives.
- Unaligned fields are classified as \`MEMORY\`.
- Objects larger than four eightbytes are classified as \`MEMORY\`.
- After merging, orphaned \`SSEUP\` chunks are converted to \`SSE\`.
- Aggregates wider than two eightbytes remain register-classified only when they form one contiguous vector class (\`SSE\` followed by \`SSEUP\` chunks); other layouts use \`MEMORY\`.
- An AVX vector descriptor without the AVX target feature returns \`UNSUPPORTED_FEATURE\` instead of guessing a calling convention.

## Safety and API contract

The descriptor graph is read-only and caller-owned. Recursive walks are depth-limited, field ranges and array strides are checked, and invalid descriptors are rejected. The output structure is committed only after successful classification, so callers never observe a partially written classification.

The current descriptor model does not attempt to model x87 \`long double\`, complex x87, bit-fields, flexible array members, variadic-call register bookkeeping, or compiler-specific vector extensions other than the explicit 128/256-bit forms. Those cases must remain on explicit adapters or be added with dedicated ABI fixtures before use.

## Validation

A Windows x64 GitHub Actions workflow compiles the classifier with Clang (\`-Wall -Wextra -Werror\`) and executes fixtures for scalar/mixed classes, nested structs, unions, arrays, vector \`SSEUP\` cleanup, AVX feature gating, unaligned layouts, large-memory fallback, malformed descriptors, and transactional error behavior.

This milestone is a reusable classification primitive only. It is not yet wired into the Mach-O import bridge registry or the XB9-97 fixed-signature thunk manager, and it does not establish general SysV-to-Win64 function-call compatibility.

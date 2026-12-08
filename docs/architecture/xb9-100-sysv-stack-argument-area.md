# XB9-100: SysV AMD64 outgoing stack argument area

## Scope

Extend the XB9-99 per-argument register planner with a placement pass for arguments assigned to memory. The planner consumes one XB9-99 argument plan for each source-level parameter, skips register-resident arguments, and emits compact stack placements that preserve original argument indices.

## Layout contract

The outgoing area is described from its lowest address, which is the caller's RSP immediately before CALL. Following the call instruction, the return address is pushed below that base; therefore the first stack-passed parameter appears at callee entry at [RSP+8], with subsequent stack parameters at increasing addresses.

Stack arguments are visited in declaration order. Each new argument offset is aligned upward to its own stack alignment, leaving required padding between prior and current arguments. The outgoing-area base alignment is at least 16 bytes and is raised to the maximum alignment required by any stack argument. The final allocation size is rounded up to that same alignment, so the caller can reserve the area while preserving the pre-CALL boundary.

Examples covered by the fixtures:
- One spilled eight-byte pointer produces a 16-byte outgoing area due to call-boundary alignment.
- A mixed signature with stack arguments at original indices 1, 3, and 4 lays them out at offsets 0, 32, and 64 when the middle argument requires 32-byte alignment.
- Register-resident arguments do not consume stack space or appear in the placement array.

## Transactional behavior

A first pass validates every incoming argument plan, counts stack-resident arguments, checks every alignment/size addition, and computes the final rounded area. Only after validation and capacity checks succeed does a second pass publish placements and area metadata. Invalid plans, insufficient capacity, and arithmetic overflow leave all output parameters untouched.

## Validation

The Windows x64 workflow compiles the XB9-98 classifier, XB9-99 register planner, XB9-100 stack-area planner, and probe with Clang under -Wall -Wextra -Werror. Executable tests cover interleaved register/stack arguments, declaration order, 16-byte call alignment, 32-byte AVX stack alignment, inter-argument and trailing padding, empty signatures, insufficient output capacity, malformed plans, and size overflow.

## Boundaries

This milestone lays out stack-resident input arguments only. It does not emit stores or machine code, build a complete call frame including saved-register areas, arrange hidden return pointers, support variadic-call register metadata, or connect the layout to generated thunks. It does not load or execute Xcode or Apple system frameworks.

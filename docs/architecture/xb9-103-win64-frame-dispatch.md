# XB9-103: Execute a Win64 target from a staged call frame

## Scope

Add a Windows x64 assembly dispatcher that consumes the XB9-102 staging object and performs a real indirect call to an ordinary Win64 target. The dispatcher reserves the 32-byte shadow area, supplies twelve bounded eight-byte outgoing stack slots, loads the first four positional GP/XMM register pairs, calls the target, then captures RAX and XMM0 into a caller-owned result snapshot.

The fixed 136-byte stack allocation keeps the call site 16-byte aligned: 32 bytes of shadow space, 96 bytes for the maximum supported stack arguments, and an 8-byte local slot for the result pointer. The dispatcher uses only volatile GP/XMM registers. Windows unwind directives describe the stack allocation.

## ABI scope

- Default Windows x64 calling convention only; no vectorcall or variadic duplication rules.
- Up to sixteen arguments, with up to twelve stack arguments.
- Both RAX and the low 128 bits of XMM0 are captured without interpreting the result type.
- Indirect aggregate/vector argument pointers remain valid because their storage is owned by the stable XB9-102 frame.
- The dispatcher does not inject a hidden Win64 structure-return pointer. The target must not throw an exception across this assembly boundary.

The C wrapper validates frame bounds and layout before entering assembly. Compile-time offset assertions keep the assembly's fixed structure offsets synchronized with the C definition.

## Validation

The Windows x64 probe executes real native callbacks through the dispatcher. It checks positional integer/floating-point arguments, a 16-byte by-reference aggregate, stack arguments beyond position four, a 64-bit integer result in RAX, a binary64 result in XMM0, and transactional rejection of malformed frames.

## Boundaries

This is the executable Win64 call side, not yet a complete SysV-to-Win64 gateway. It accepts an already-materialized frame and does not capture live SysV incoming registers or stack arguments, adapt a SysV return convention for its caller, handle hidden Win64 sret, translate exception/unwind metadata across ABIs, or load/execute Xcode or Apple frameworks.

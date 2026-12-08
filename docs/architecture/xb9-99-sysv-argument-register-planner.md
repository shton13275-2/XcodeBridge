# XB9-99: SysV AMD64 argument register allocation planner

## Scope

Build on the XB9-98 type classifier by assigning a single argument's eightbyte classes to the SysV AMD64 argument register banks. This stage provides a deterministic planning primitive; it does not yet generate machine code or invoke a target.

The six INTEGER argument registers are ordered RDI, RSI, RDX, RCX, R8, R9. The eight SSE argument registers are ordered XMM0 through XMM7. SSEUP eightbytes occupy upper lanes of the previously selected vector register and do not consume a second register-bank entry. A 256-bit vector uses the corresponding YMM register index when the target classification enabled AVX.

## Atomic aggregate allocation

The planner counts all INTEGER and SSE register requirements before changing the signature-wide register state. If every required register is available, it assigns the argument's chunks and commits both counters. If either bank is exhausted, the complete argument is assigned to memory and neither counter advances. This prevents a half-register/half-stack aggregate and preserves the psABI's rollback behavior.

The planner can be called sequentially for each argument in a function prototype. Its state is caller-owned and tracks only the two register-bank cursors. The planner reports per-argument stack byte size rounded to an eight-byte slot and a stack alignment of at least eight bytes, preserving a larger declared type alignment. Final outgoing-area offsets and inter-argument padding remain the responsibility of the later call-frame builder.

## Output model

Every eightbyte receives a location:
- INTEGER: one register from RDI..R9.
- SSE: one register from XMM0..XMM7.
- SSEUP: a later eightbyte lane of the preceding SSE register, sharing its register index.
- NO_CLASS: no register location.
- MEMORY or bank exhaustion: the entire argument is stack-resident.

The plan records vector lane and width metadata so a later gateway can distinguish XMM and YMM argument forms. No register reservation is committed on invalid input or an aggregate spill.

## Validation

The Windows x64 workflow compiles the classifier, planner, and probe together with Clang under \`-Wall -Wextra -Werror\`. Tests exercise sequential mixed-bank allocation, the register order, XMM/YMM lane sharing, independent GP/SSE exhaustion, atomic rollback when one bank runs out, stack size/alignment metadata, and transactional rejection of malformed classifications.

## Boundaries

This is not yet a complete function-signature planner, result-register classifier, stack-frame packer, call-gate generator, or thunk manager integration. It supports the INTEGER/SSE/SSEUP/MEMORY classes emitted by XB9-98 only. x87 classes, variadic AL bookkeeping, hidden structure-return parameters, and cross-ABI exception behavior remain outside this milestone.

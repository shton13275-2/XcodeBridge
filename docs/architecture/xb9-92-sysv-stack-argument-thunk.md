# XB9-92: Seven-argument SysV to Win64 stack thunk

## Exact prototype

This stage adds one fixed, non-variadic prototype:

- Guest: SysV AMD64 `uintptr_t function(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t)`
- Host: Microsoft x64 callback with the same seven `uintptr_t` parameters and return type.

The prototype is deliberately exact. No prototype inference or arbitrary argument count is implied.

## ABI translation

The SysV guest places arguments 1-6 in RDI, RSI, RDX, RCX, R8 and R9. Argument 7 is at `[RSP+8]` on gateway entry.

The Win64 callback places arguments 1-4 in RCX, RDX, R8 and R9. Arguments 5-7 are stack-passed at callee-entry offsets `[RSP+40]`, `[RSP+48]` and `[RSP+56]`, after the 32-byte shadow area.

The gateway reserves 56 bytes: 32 bytes of shadow space plus three 8-byte stack arguments. SysV entry RSP is 8 mod 16, so subtracting 56 produces a 16-byte-aligned Win64 call site. After allocation, the incoming seventh argument is at `[RSP+64]`; the gateway copies it to the Win64 third stack-argument slot `[RSP+48]`. Incoming SysV arguments 5 and 6 are copied from R8/R9 to the first two Win64 stack-argument slots. Arguments 1-4 are moved into the Win64 register positions.

R10 is used only as volatile scratch. R11 retains the per-symbol callback address from the generated stub. The gateway's 56-byte stack allocation is described by SEH unwind metadata.

## Manager

The common W^X thunk-page allocator is reused. Each generated entry embeds its exact Win64 callback and jumps to the seven-argument gateway. The public manager adds a distinct seven-argument callback type and create/destroy functions while reusing the common owned page descriptor.

## Windows validation

The dedicated probe creates two independent callback thunks and verifies:

- both generated pages are committed and `PAGE_EXECUTE_READ`;
- the guest call is compiled as SysV with six register arguments and a seventh stack argument;
- the Windows callback receives all seven distinct values in the expected order, including arguments 5-7 on its stack;
- each thunk reaches only its own callback and returns the expected result;
- invalid callback / output arguments are rejected; and
- both pages are released and their descriptors are cleared, with repeated destruction remaining safe.

The Windows workflow also checks explicit runtime markers for the stack argument and per-symbol dispatch.

## Boundaries

This stage proves one fixed seven-pointer-sized-argument callback shape. It does not add arbitrary argument-count marshalling, variadic ABI forwarding, floating-point or aggregate argument classification, exception translation, or cross-ABI unwind translation. The seven-argument signature is exposed by the standalone thunk manager but is not yet part of the Mach-O heterogeneous application callback registry. No genuine Xcode binary or Apple runtime is loaded or executed.

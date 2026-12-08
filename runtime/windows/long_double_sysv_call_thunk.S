/*
 * XB9-82: One fixed-target SysV AMD64 long-double call thunk.
 *
 * This is x86_64 assembly because the Windows compiler's native long double
 * is binary64, while the guest ABI contract here is Darwin x87 ext80:
 *   - argument: 16-byte stack slot, ten meaningful little-endian ext80 bytes
 *   - result: ext80 in x87 ST(0)
 *
 * The Windows callback symbol is deliberately explicit. This is a
 * symbol-specific proof, not a generic callback thunk generator.
 */

.intel_syntax noprefix
.text
.p2align 4
.globl xb9_sysv_ext80_unary_double_thunk
.seh_proc xb9_sysv_ext80_unary_double_thunk
xb9_sysv_ext80_unary_double_thunk:
    /* On entry, RSP points at the return address; arg #1 starts at RSP+8. */
    push rbp
    .seh_pushreg rbp
    mov rbp, rsp
    .seh_setframe rbp, 0
    sub rsp, 32
    .seh_stackalloc 32
    .seh_endprologue

    lea rdi, [rbp + 16]                       /* input ext80 bytes */
    lea rsi, [rip + xb9_windows_double_callback]
    lea rdx, [rbp - 32]                       /* staged ext80 result */
    lea rcx, [rbp - 4]                        /* input inexact flag */
    call xb9_bridge_ext80_unary_to_win64

    test eax, eax
    jne .Lxb9_ext80_bridge_error

    /* SysV AMD64 returns long double in x87 ST(0). */
    fld tbyte ptr [rbp - 32]
    leave
    ret

.Lxb9_ext80_bridge_error:
    /* Fail closed with the canonical x87 quiet NaN for invalid inputs. */
    movabs rax, 0xC000000000000000
    mov qword ptr [rbp - 32], rax
    mov word ptr [rbp - 24], 0x7FFF
    fld tbyte ptr [rbp - 32]
    leave
    ret
.seh_endproc

.p2align 4
.globl xb9_test_call_sysv_ext80_unary
.seh_proc xb9_test_call_sysv_ext80_unary
xb9_test_call_sysv_ext80_unary:
    /*
     * Test-only SysV helper called from C using sysv_abi. It copies a ten-byte
     * value into the ABI's 16-byte stack argument slot, calls the thunk, then
     * stores and pops ST(0) to the caller's ten-byte output buffer.
     */
    push rbx
    .seh_pushreg rbx
    sub rsp, 16
    .seh_stackalloc 16
    .seh_endprologue

    mov rbx, rsi                               /* output ext80 pointer */
    mov rax, rdi                               /* input ext80 pointer */
    mov r10, qword ptr [rax]
    mov qword ptr [rsp], r10
    mov qword ptr [rsp + 8], 0
    movzx r10d, word ptr [rax + 8]
    mov word ptr [rsp + 8], r10w

    call xb9_sysv_ext80_unary_double_thunk

    fstp tbyte ptr [rsp]                       /* store and pop ST(0) */
    mov rax, qword ptr [rsp]
    mov qword ptr [rbx], rax
    mov ax, word ptr [rsp + 8]
    mov word ptr [rbx + 8], ax

    add rsp, 16
    pop rbx
    xor eax, eax
    ret
.seh_endproc

/*
 * XB9-83: Shared target-selecting gateway for generated per-symbol stubs.
 *
 * The generated 23-byte stub places its Win64 callback pointer in R11 and
 * jumps here. R11 is volatile in both x64 ABIs. This gateway preserves the
 * Win64 nonvolatile registers it uses even though its guest entry ABI is SysV.
 */
.p2align 4
.globl xb9_sysv_ext80_unary_double_gateway
.seh_proc xb9_sysv_ext80_unary_double_gateway
xb9_sysv_ext80_unary_double_gateway:
    push rsi
    .seh_pushreg rsi
    push rdi
    .seh_pushreg rdi
    push rbp
    .seh_pushreg rbp
    mov rbp, rsp
    .seh_setframe rbp, 0
    sub rsp, 32
    .seh_stackalloc 32
    .seh_endprologue

    mov rsi, r11                               /* configured Win64 callback */
    lea rdi, [rbp + 32]                        /* incoming ext80 stack slot */
    lea rdx, [rbp - 32]                        /* staged ext80 result */
    lea rcx, [rbp - 4]                         /* input inexact flag */
    call xb9_bridge_ext80_unary_to_win64

    test eax, eax
    jne .Lxb9_ext80_dynamic_bridge_error

    fld tbyte ptr [rbp - 32]
    jmp .Lxb9_ext80_dynamic_bridge_return

.Lxb9_ext80_dynamic_bridge_error:
    /* Invalid guest encoding: no callback call, deterministic qNaN in ST(0). */
    movabs rax, 0xC000000000000000
    mov qword ptr [rbp - 32], rax
    mov word ptr [rbp - 24], 0x7FFF
    fld tbyte ptr [rbp - 32]

.Lxb9_ext80_dynamic_bridge_return:
    add rsp, 32
    pop rbp
    pop rdi
    pop rsi
    ret
.seh_endproc

.p2align 4
.globl xb9_test_call_sysv_ext80_unary_entry
.seh_proc xb9_test_call_sysv_ext80_unary_entry
xb9_test_call_sysv_ext80_unary_entry:
    /*
     * Test-only indirect SysV caller:
     *   RDI = generated entry point
     *   RSI = ten-byte ext80 input
     *   RDX = ten-byte ext80 output
     */
    push rbx
    .seh_pushreg rbx
    sub rsp, 16
    .seh_stackalloc 16
    .seh_endprologue

    mov rbx, rdx                               /* output buffer */
    mov rax, rsi                               /* input buffer */
    mov r11, rdi                               /* generated entry address */
    mov r10, qword ptr [rax]
    mov qword ptr [rsp], r10
    mov qword ptr [rsp + 8], 0
    movzx r10d, word ptr [rax + 8]
    mov word ptr [rsp + 8], r10w

    call r11

    fstp tbyte ptr [rsp]                       /* store and pop x87 result */
    mov rax, qword ptr [rsp]
    mov qword ptr [rbx], rax
    mov ax, word ptr [rsp + 8]
    mov word ptr [rbx + 8], ax

    add rsp, 16
    pop rbx
    xor eax, eax
    ret
.seh_endproc

/*
 * XB9-87: pointer-sized integer unary SysV -> Win64 gateway.
 *
 * Guest entry: uintptr_t f(uintptr_t), first argument in RDI.
 * Win64 callback: uintptr_t f(uintptr_t), first argument in RCX.
 *
 * The generated stub places its per-symbol callback address in R11 and
 * jumps here. R10/R11 and RAX/RCX are volatile under both ABIs.
 */
.p2align 4
.globl xb9_sysv_pointer_unary_gateway
.seh_proc xb9_sysv_pointer_unary_gateway
xb9_sysv_pointer_unary_gateway:
    mov rcx, rdi                              /* SysV arg #1 -> Win64 RCX */
    sub rsp, 40                               /* 32-byte shadow + alignment */
    .seh_stackalloc 40
    .seh_endprologue
    call r11                                  /* configured Win64 callback */
    add rsp, 40
    ret
.seh_endproc

.p2align 4
.globl xb9_test_call_sysv_pointer_unary_entry
.seh_proc xb9_test_call_sysv_pointer_unary_entry
xb9_test_call_sysv_pointer_unary_entry:
    /*
     * Test-only SysV caller:
     *   RDI = generated guest entry point
     *   RSI = uintptr_t argument
     *   RAX = callback result
     */
    push rbx
    .seh_pushreg rbx
    .seh_endprologue
    mov r11, rdi
    mov rdi, rsi
    call r11
    pop rbx
    ret
.seh_endproc

.p2align 4
.globl xb9_test_call_sysv_pointer_unary_entry_win64
.seh_proc xb9_test_call_sysv_pointer_unary_entry_win64
xb9_test_call_sysv_pointer_unary_entry_win64:
    /*
     * Test-only Windows ABI wrapper:
     *   RCX = generated SysV entry point
     *   RDX = uintptr_t guest argument
     *
     * Save RDI because it is nonvolatile in the Windows x64 ABI, then call
     * the generated guest entry with its first argument in SysV RDI.
     */
    push rdi
    .seh_pushreg rdi
    .seh_endprologue
    mov r11, rcx
    mov rdi, rdx
    call r11
    pop rdi
    ret
.seh_endproc

/*
 * XB9-89: two-pointer-sized-argument SysV -> Win64 gateway.
 *
 * Guest: uintptr_t f(uintptr_t, uintptr_t), arguments RDI/RSI.
 * Host:  uintptr_t f(uintptr_t, uintptr_t), arguments RCX/RDX.
 *
 * The generated per-symbol stub places the configured callback in R11.
 * Both arguments are translated explicitly; the gateway owns Win64 shadow
 * space and call-site alignment. RAX is returned unchanged.
 */
.p2align 4
.globl xb9_sysv_pointer_binary_gateway
.seh_proc xb9_sysv_pointer_binary_gateway
xb9_sysv_pointer_binary_gateway:
    mov rcx, rdi                              /* SysV arg #1 -> Win64 RCX */
    mov rdx, rsi                              /* SysV arg #2 -> Win64 RDX */
    sub rsp, 40                               /* shadow space + alignment */
    .seh_stackalloc 40
    .seh_endprologue
    call r11
    add rsp, 40
    ret
.seh_endproc

.p2align 4
.globl xb9_test_call_sysv_pointer_binary_entry
.seh_proc xb9_test_call_sysv_pointer_binary_entry
xb9_test_call_sysv_pointer_binary_entry:
    /*
     * Test-only SysV caller:
     *   RDI = generated entry point
     *   RSI = first uintptr_t argument
     *   RDX = second uintptr_t argument
     */
    sub rsp, 8
    .seh_stackalloc 8
    .seh_endprologue
    mov r11, rdi
    mov rdi, rsi
    mov rsi, rdx
    call r11
    add rsp, 8
    ret
.seh_endproc

/*
 * XB9-90: four-argument SysV -> Win64 integer/pointer gateway.
 *
 * Guest argument registers: RDI, RSI, RDX, RCX.
 * Win64 argument registers: RCX, RDX, R8, R9.
 *
 * RDX and RCX are sources for later Windows argument registers, so preserve
 * them before overwriting either destination. R10 is volatile scratch;
 * R11 retains the generated stub's callback target.
 */
.p2align 4
.globl xb9_sysv_pointer_quad_gateway
.seh_proc xb9_sysv_pointer_quad_gateway
xb9_sysv_pointer_quad_gateway:
    mov r10, rdx                              /* preserve guest arg #3 */
    mov r9, rcx                               /* guest arg #4 -> Win64 R9 */
    mov rcx, rdi                              /* guest arg #1 -> Win64 RCX */
    mov rdx, rsi                              /* guest arg #2 -> Win64 RDX */
    mov r8, r10                               /* guest arg #3 -> Win64 R8 */
    sub rsp, 40                               /* shadow space + alignment */
    .seh_stackalloc 40
    .seh_endprologue
    call r11
    add rsp, 40
    ret
.seh_endproc

/*
 * XB9-92: seven-pointer-argument SysV -> Win64 gateway.
 *
 * SysV guest: args 1-6 in RDI/RSI/RDX/RCX/R8/R9, arg 7 at entry RSP+8.
 * Win64 host: args 1-4 in RCX/RDX/R8/R9, args 5-7 on the outgoing stack.
 *
 * The 56-byte frame is exactly 32 bytes of Win64 shadow space plus three
 * 8-byte stack arguments. Entry RSP is 8 mod 16; subtracting 56 aligns the
 * outgoing call site to 16 bytes. After allocation, incoming arg 7 is at
 * [RSP+64] and the Win64 outgoing arg slots are [RSP+32], +40 and +48.
 */
.p2align 4
.globl xb9_sysv_pointer_septenary_gateway
.seh_proc xb9_sysv_pointer_septenary_gateway
xb9_sysv_pointer_septenary_gateway:
    sub rsp, 56
    .seh_stackalloc 56
    .seh_endprologue

    /* Copy the incoming SysV stack argument before reusing scratch registers. */
    mov r10, qword ptr [rsp + 64]
    mov qword ptr [rsp + 48], r10             /* Win64 arg #7 */
    mov qword ptr [rsp + 40], r9              /* SysV arg #6 -> Win64 stack */
    mov qword ptr [rsp + 32], r8              /* SysV arg #5 -> Win64 stack */

    mov r10, rdx                              /* preserve SysV arg #3 */
    mov r9, rcx                               /* SysV arg #4 -> Win64 R9 */
    mov rcx, rdi                              /* SysV arg #1 -> Win64 RCX */
    mov rdx, rsi                              /* SysV arg #2 -> Win64 RDX */
    mov r8, r10                               /* SysV arg #3 -> Win64 R8 */
    call r11

    add rsp, 56
    ret
.seh_endproc

.p2align 4
.globl xb9_test_call_sysv_pointer_quad_entry
.seh_proc xb9_test_call_sysv_pointer_quad_entry
xb9_test_call_sysv_pointer_quad_entry:
    /*
     * Test-only SysV caller:
     *   RDI = generated entry point
     *   RSI/RDX/RCX/R8 = four uintptr_t guest arguments
     */
    sub rsp, 8
    .seh_stackalloc 8
    .seh_endprologue
    mov r11, rdi
    mov rdi, rsi
    mov rsi, rdx
    mov rdx, rcx
    mov rcx, r8
    call r11
    add rsp, 8
    ret
.seh_endproc

/*
 * XB9-93 test caller: Win64 wrapper for a seven-argument SysV entry point.
 * RCX=entry, RDX/R8/R9=guest args 1-3, [entry RSP+40..+64]=guest args 4-7.
 * RDI/RSI are preserved for Win64; the outgoing SysV seventh argument is
 * placed at the caller's [RSP] slot before CALL.
 */
.p2align 4
.globl xb9_test_call_sysv_pointer_septenary_entry_win64
.seh_proc xb9_test_call_sysv_pointer_septenary_entry_win64
xb9_test_call_sysv_pointer_septenary_entry_win64:
    push rdi
    .seh_pushreg rdi
    push rsi
    .seh_pushreg rsi
    sub rsp, 24
    .seh_stackalloc 24
    .seh_endprologue

    mov r11, rcx                              /* generated SysV entry */
    mov r10, qword ptr [rsp + 104]           /* guest arg #7 */
    mov qword ptr [rsp], r10                 /* SysV caller stack arg #7 */
    mov r10, qword ptr [rsp + 80]            /* guest arg #4 */
    mov rax, qword ptr [rsp + 88]            /* guest arg #5 */
    mov rcx, qword ptr [rsp + 96]            /* guest arg #6 */

    mov rdi, rdx                              /* guest arg #1 */
    mov rsi, r8                               /* guest arg #2 */
    mov rdx, r9                               /* guest arg #3 */
    mov r9, rcx                               /* guest arg #6 */
    mov rcx, r10                              /* guest arg #4 */
    mov r8, rax                               /* guest arg #5 */
    call r11

    add rsp, 24
    pop rsi
    pop rdi
    ret
.seh_endproc

/*
 * XB9-94: Mixed SysV integer/SSE arguments -> Win64 positional registers.
 *
 * Guest prototype: uintptr_t f(uintptr_t, double, uintptr_t)
 *   SysV: RDI, XMM0, RSI (integer and SSE register classes allocate separately).
 *   Win64: RCX, XMM1, R8 (registers follow argument position).
 *
 * The return value is an integer in RAX in both ABIs. The gateway allocates
 * 32-byte Win64 shadow space plus 8 bytes of alignment padding.
 */
.p2align 4
.globl xb9_sysv_pointer_double_pointer_gateway
.seh_proc xb9_sysv_pointer_double_pointer_gateway
xb9_sysv_pointer_double_pointer_gateway:
    sub rsp, 40
    .seh_stackalloc 40
    .seh_endprologue

    mov rcx, rdi                              /* guest arg #1 -> Win64 RCX */
    movsd xmm1, xmm0                          /* guest arg #2 -> Win64 XMM1 */
    mov r8, rsi                               /* guest arg #3 -> Win64 R8 */
    call r11

    add rsp, 40
    ret
.seh_endproc

/*
 * XB9-94 test caller: Win64 wrapper that issues a SysV mixed-register call.
 * Win64 wrapper args: RCX=entry, RDX=first, XMM2=double, R9=third.
 * SysV target args: RDI=first, XMM0=double, RSI=third.
 */
.p2align 4
.globl xb9_test_call_sysv_pointer_double_pointer_entry_win64
.seh_proc xb9_test_call_sysv_pointer_double_pointer_entry_win64
xb9_test_call_sysv_pointer_double_pointer_entry_win64:
    push rdi
    .seh_pushreg rdi
    push rsi
    .seh_pushreg rsi
    sub rsp, 8
    .seh_stackalloc 8
    .seh_endprologue

    mov r11, rcx
    mov rdi, rdx
    movsd xmm0, xmm2
    mov rsi, r9
    call r11

    add rsp, 8
    pop rsi
    pop rdi
    ret
.seh_endproc


/*
 * XB9-95: one exact mixed-class 16-byte aggregate argument.
 *
 * SysV guest: uintptr_t f(struct { double floating; uintptr_t integer; })
 *   aggregate eightbytes are classified SSE + INTEGER, passed in XMM0 + RDI.
 * Win64 callback: the 16-byte aggregate is passed indirectly; RCX points to
 *   a caller-owned, 16-byte-aligned temporary.
 *
 * The 56-byte frame gives 32 bytes of shadow space, a 16-byte temporary at
 * [RSP+32], and 8 bytes of alignment padding. The temporary exists only for
 * the callback duration. RAX is the integer result in both ABIs.
 */
.p2align 4
.globl xb9_sysv_mixed_aggregate_gateway
.seh_proc xb9_sysv_mixed_aggregate_gateway
xb9_sysv_mixed_aggregate_gateway:
    sub rsp, 56
    .seh_stackalloc 56
    .seh_endprologue

    movsd qword ptr [rsp + 32], xmm0          /* aggregate SSE eightbyte */
    mov qword ptr [rsp + 40], rdi             /* aggregate INTEGER eightbyte */
    lea rcx, [rsp + 32]                        /* Win64 by-reference aggregate */
    call r11

    add rsp, 56
    ret
.seh_endproc

/*
 * Test-only Win64 wrapper issuing a SysV aggregate call.
 * Win64 wrapper args: RCX=entry, XMM1=floating, R8=integer.
 * SysV guest aggregate: XMM0=floating, RDI=integer.
 */
.p2align 4
.globl xb9_test_call_sysv_mixed_aggregate_entry_win64
.seh_proc xb9_test_call_sysv_mixed_aggregate_entry_win64
xb9_test_call_sysv_mixed_aggregate_entry_win64:
    push rdi
    .seh_pushreg rdi
    .seh_endprologue

    mov r11, rcx
    movsd xmm0, xmm1
    mov rdi, r8
    call r11

    pop rdi
    ret
.seh_endproc


/*
 * XB9-96: return one exact mixed-class 16-byte aggregate from a Win64 callback.
 *
 * SysV guest result: struct { double floating; uintptr_t integer; }
 *   SSE result -> XMM0; INTEGER result -> RAX.
 * Win64 callback result: 16-byte structure returned indirectly.
 *   Caller-provided result buffer address is the hidden first argument in RCX;
 *   the callback returns that same address in RAX.
 *
 * The gateway reserves shadow space and an aligned 16-byte local result
 * buffer at [RSP+32]. It then translates the buffer's fields into XMM0 + RAX.
 */
.p2align 4
.globl xb9_sysv_mixed_aggregate_return_gateway
.seh_proc xb9_sysv_mixed_aggregate_return_gateway
xb9_sysv_mixed_aggregate_return_gateway:
    sub rsp, 56
    .seh_stackalloc 56
    .seh_endprologue

    lea rcx, [rsp + 32]                        /* Win64 hidden result pointer */
    call r11                                  /* callback fills 16-byte result */
    movsd xmm0, qword ptr [rsp + 32]           /* SysV SSE result */
    mov rax, qword ptr [rsp + 40]              /* SysV INTEGER result */

    add rsp, 56
    ret
.seh_endproc

/*
 * Test-only Win64 wrapper:
 *   RCX = generated SysV entry point
 * It calls the no-argument SysV function, then folds XMM0/RAX into a scalar
 * so the MSVC application probe can validate both returned fields.
 */
.p2align 4
.globl xb9_test_call_sysv_mixed_aggregate_return_entry_win64
.seh_proc xb9_test_call_sysv_mixed_aggregate_return_entry_win64
xb9_test_call_sysv_mixed_aggregate_return_entry_win64:
    mov r11, rcx
    sub rsp, 40                               /* Win64 shadow + alignment */
    .seh_stackalloc 40
    .seh_endprologue
    call r11
    add rsp, 40

    movq rdx, xmm0
    xor rax, rdx
    ret
.seh_endproc



/*
 * XB9-110 test caller:
 * Win64 args: RCX=entry, RDX=first user arg, R8=caller-owned result buffer.
 * SysV guest: RDI=hidden result pointer, RSI=first user argument.
 * The SysV entry must echo the RDI buffer in RAX.
 */
.p2align 4
.globl xb9_test_call_sysv_large_aggregate_return_entry_win64
.seh_proc xb9_test_call_sysv_large_aggregate_return_entry_win64
xb9_test_call_sysv_large_aggregate_return_entry_win64:
    push rdi
    .seh_pushreg rdi
    push rsi
    .seh_pushreg rsi
    sub rsp, 40
    .seh_stackalloc 40
    .seh_endprologue

    mov r11, rcx
    mov rdi, r8
    mov rsi, rdx
    call r11

    add rsp, 40
    pop rsi
    pop rdi
    ret
.seh_endproc


/*
 * XB9-111: Return a 16-byte INTEGER+INTEGER SysV aggregate via RAX/RDX.
 * Win64 caller invokes a no-argument SysV entry thunk and folds both return
 * registers into RAX for an ordinary C test assertion.
 */
.p2align 4
.globl xb9_test_call_sysv_integer_pair_return_entry_win64
.seh_proc xb9_test_call_sysv_integer_pair_return_entry_win64
xb9_test_call_sysv_integer_pair_return_entry_win64:
    sub rsp, 40
    .seh_stackalloc 40
    .seh_endprologue

    mov r11, rcx
    call r11
    mov r10, rdx
    xor rax, r10

    add rsp, 40
    ret
.seh_endproc


/*
 * XB9-112: Fold both SysV SSE aggregate return registers into a scalar
 * fingerprint for the Windows-native runtime-application probe.
 */
.p2align 4
.globl xb9_test_call_sysv_sse_pair_return_entry_win64
.seh_proc xb9_test_call_sysv_sse_pair_return_entry_win64
xb9_test_call_sysv_sse_pair_return_entry_win64:
    sub rsp, 40
    .seh_stackalloc 40
    .seh_endprologue

    mov r11, rcx
    call r11
    movq rax, xmm0
    movq r10, xmm1
    xor rax, r10

    add rsp, 40
    ret
.seh_endproc


/*
 * XB9-113: Fold the INTEGER (RAX) and SSE (XMM0) return words into a scalar
 * fingerprint so the Win64 runtime-application probe can verify both.
 */
.p2align 4
.globl xb9_test_call_sysv_integer_sse_return_entry_win64
.seh_proc xb9_test_call_sysv_integer_sse_return_entry_win64
xb9_test_call_sysv_integer_sse_return_entry_win64:
    sub rsp, 40
    .seh_stackalloc 40
    .seh_endprologue

    mov r11, rcx
    call r11
    movq r10, xmm0
    xor rax, r10

    add rsp, 40
    ret
.seh_endproc

/*
 * XB9-97: one exact mixed-class aggregate argument AND return.
 *
 * SysV guest:
 *   struct { double floating; uintptr_t integer }
 *   argument: SSE eightbyte in XMM0, INTEGER eightbyte in RDI
 *   result: SSE eightbyte in XMM0, INTEGER eightbyte in RAX
 *
 * Win64 callback:
 *   hidden structure-return pointer in RCX
 *   16-byte aggregate argument is passed indirectly in RDX
 *
 * The 72-byte frame provides 32-byte shadow space, a 16-byte input temporary
 * at [RSP+32], a 16-byte output temporary at [RSP+48], and 8 bytes of padding.
 * Entry RSP is 8 mod 16, so subtracting 72 aligns the Win64 call site.
 */
.p2align 4
.globl xb9_sysv_mixed_aggregate_roundtrip_gateway
.seh_proc xb9_sysv_mixed_aggregate_roundtrip_gateway
xb9_sysv_mixed_aggregate_roundtrip_gateway:
    sub rsp, 72
    .seh_stackalloc 72
    .seh_endprologue

    movsd qword ptr [rsp + 32], xmm0          /* input SSE eightbyte */
    mov qword ptr [rsp + 40], rdi             /* input INTEGER eightbyte */
    lea rcx, [rsp + 48]                       /* hidden aggregate return buffer */
    lea rdx, [rsp + 32]                       /* Win64 indirect aggregate argument */
    call r11                                  /* configured Win64 callback */

    movsd xmm0, qword ptr [rsp + 48]          /* SysV SSE result */
    mov rax, qword ptr [rsp + 56]             /* SysV INTEGER result */
    add rsp, 72
    ret
.seh_endproc

/*
 * Test-only Win64 wrapper issuing a SysV mixed-aggregate round-trip call.
 * Win64 args: RCX=entry, XMM1=input floating field, R8=input integer field.
 * Return a scalar fingerprint containing both SysV result eightbytes.
 */
.p2align 4
.globl xb9_test_call_sysv_mixed_aggregate_roundtrip_entry_win64
.seh_proc xb9_test_call_sysv_mixed_aggregate_roundtrip_entry_win64
xb9_test_call_sysv_mixed_aggregate_roundtrip_entry_win64:
    push rdi
    .seh_pushreg rdi
    .seh_endprologue

    mov r11, rcx
    movsd xmm0, xmm1
    mov rdi, r8
    call r11

    movq rdx, xmm0
    xor rax, rdx
    pop rdi
    ret
.seh_endproc

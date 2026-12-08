/*
 * XB9-104: Capture live SysV AMD64 argument state before crossing into C.
 *
 * Entry protocol:
 *   R10 = pointer to xb9_sysv_amd64_entry_context
 *   RDI, RSI, RDX, RCX, R8, R9 = SysV INTEGER argument registers
 *   XMM0..XMM7 = SysV SSE argument registers (low 128 bits)
 *   original [RSP+8] = first incoming stack argument
 *
 * The context pointer in R10 is supplied by a future per-symbol stub or by
 * the test caller. The gateway saves every argument register before calling
 * any helper. It preserves SysV's callee-saved RBX and uses only volatile
 * registers otherwise. The C helper and the downstream Win64 dispatcher are
 * described by ordinary Windows x64 unwind/calling-convention metadata.
 */

.intel_syntax noprefix
.text
.p2align 4
.globl xb9_sysv_amd64_sysv_entry_gateway
.seh_proc xb9_sysv_amd64_sysv_entry_gateway
xb9_sysv_amd64_sysv_entry_gateway:
    /* Capture the six SysV INTEGER argument registers. */
    mov qword ptr [r10], rdi
    mov qword ptr [r10 + 8], rsi
    mov qword ptr [r10 + 16], rdx
    mov qword ptr [r10 + 24], rcx
    mov qword ptr [r10 + 32], r8
    mov qword ptr [r10 + 40], r9

    /* Capture low 128 bits of all eight SysV SSE argument registers. */
    movdqu xmmword ptr [r10 + 48], xmm0
    movdqu xmmword ptr [r10 + 64], xmm1
    movdqu xmmword ptr [r10 + 80], xmm2
    movdqu xmmword ptr [r10 + 96], xmm3
    movdqu xmmword ptr [r10 + 112], xmm4
    movdqu xmmword ptr [r10 + 128], xmm5
    movdqu xmmword ptr [r10 + 144], xmm6
    movdqu xmmword ptr [r10 + 160], xmm7

    /* SysV caller's stack arguments begin immediately above the return PC. */
    lea rax, [rsp + 8]
    mov qword ptr [r10 + 176], rax

    push rbx
    .seh_pushreg rbx
    mov rbx, r10
    sub rsp, 32
    .seh_stackalloc 32
    .seh_endprologue

    mov rcx, rbx
    call xb9_sysv_amd64_capture_and_invoke

    /* Return the supported scalar in the ABI-mandated register bank. */
    mov rax, qword ptr [rbx + 6688]
    mov rdx, qword ptr [rbx + 6696]
    movdqu xmm0, xmmword ptr [rbx + 6704]
    movdqu xmm1, xmmword ptr [rbx + 6720]

    add rsp, 32
    pop rbx
    ret
.seh_endproc


/*
 * XB9-105: Reentrant SysV entry gateway with per-thread context acquisition.
 *
 * R10 points to immutable binding metadata. Layout after the prologue:
 *   [RSP + 0..31]    Win64 helper shadow space
 *   [RSP + 32..79]   six SysV GP argument registers
 *   [RSP + 80..207]  XMM0..XMM7 (low 128 bits)
 *   [RSP + 208..215] incoming SysV stack-argument pointer
 *   [RSP + 216..223] padding
 *   [RSP + 224..271] raw Win64 return snapshot (RAX, RDX, XMM0, XMM1)
 *
 * SysV entry RSP is 8 mod 16. PUSH RBX and SUB 272 leave RSP 16-byte aligned
 * at the Win64 helper call. The snapshot does not overlap the 32-byte shadow
 * space, so the helper may spill its register parameters normally.
 */
.p2align 4
.globl xb9_sysv_amd64_sysv_tls_entry_gateway
.seh_proc xb9_sysv_amd64_sysv_tls_entry_gateway
xb9_sysv_amd64_sysv_tls_entry_gateway:
    push rbx
    .seh_pushreg rbx
    sub rsp, 272
    .seh_stackalloc 272
    .seh_endprologue

    mov rbx, r10

    /* Capture all incoming SysV INTEGER registers before helper calls. */
    mov qword ptr [rsp + 32], rdi
    mov qword ptr [rsp + 40], rsi
    mov qword ptr [rsp + 48], rdx
    mov qword ptr [rsp + 56], rcx
    mov qword ptr [rsp + 64], r8
    mov qword ptr [rsp + 72], r9

    /* Capture low 128 bits of XMM0..XMM7. */
    movdqu xmmword ptr [rsp + 80], xmm0
    movdqu xmmword ptr [rsp + 96], xmm1
    movdqu xmmword ptr [rsp + 112], xmm2
    movdqu xmmword ptr [rsp + 128], xmm3
    movdqu xmmword ptr [rsp + 144], xmm4
    movdqu xmmword ptr [rsp + 160], xmm5
    movdqu xmmword ptr [rsp + 176], xmm6
    movdqu xmmword ptr [rsp + 192], xmm7

    lea rax, [rsp + 288]
    mov qword ptr [rsp + 208], rax

    mov rcx, rbx
    lea rdx, [rsp + 32]
    lea r8, [rsp + 224]
    call xb9_sysv_amd64_tls_capture_and_invoke

    mov rax, qword ptr [rsp + 224]
    mov rdx, qword ptr [rsp + 232]
    movdqu xmm0, xmmword ptr [rsp + 240]
    movdqu xmm1, xmmword ptr [rsp + 256]

    add rsp, 272
    pop rbx
    ret
.seh_endproc

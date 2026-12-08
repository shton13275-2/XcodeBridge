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
    movdqu xmm0, xmmword ptr [rbx + 6704]

    add rsp, 32
    pop rbx
    ret
.seh_endproc


/*
 * XB9-105: Reentrant SysV entry gateway with per-thread context acquisition.
 *
 * R10 points to an immutable xb9_sysv_amd64_entry_binding. The gateway first
 * creates a private stack snapshot of the incoming SysV registers and stack
 * pointer, then asks the Win64 C helper to borrow a TLS context slot. The
 * output snapshot is kept in this stack frame so nested calls cannot overwrite
 * an outer call's return values.
 *
 * Layout after push RBX and subtract 224:
 *   [RSP + 0..183]   SysV entry register snapshot
 *   [RSP + 184..191] alignment padding
 *   [RSP + 192..223] raw Win64 return snapshot
 * Original incoming stack argument base is [RSP + 240].
 */
.p2align 4
.globl xb9_sysv_amd64_sysv_tls_entry_gateway
.seh_proc xb9_sysv_amd64_sysv_tls_entry_gateway
xb9_sysv_amd64_sysv_tls_entry_gateway:
    push rbx
    .seh_pushreg rbx
    sub rsp, 224
    .seh_stackalloc 224
    .seh_endprologue

    mov rbx, r10

    /* Capture all incoming SysV INTEGER registers before helper calls. */
    mov qword ptr [rsp], rdi
    mov qword ptr [rsp + 8], rsi
    mov qword ptr [rsp + 16], rdx
    mov qword ptr [rsp + 24], rcx
    mov qword ptr [rsp + 32], r8
    mov qword ptr [rsp + 40], r9

    /* Capture low 128 bits of XMM0..XMM7. */
    movdqu xmmword ptr [rsp + 48], xmm0
    movdqu xmmword ptr [rsp + 64], xmm1
    movdqu xmmword ptr [rsp + 80], xmm2
    movdqu xmmword ptr [rsp + 96], xmm3
    movdqu xmmword ptr [rsp + 112], xmm4
    movdqu xmmword ptr [rsp + 128], xmm5
    movdqu xmmword ptr [rsp + 144], xmm6
    movdqu xmmword ptr [rsp + 160], xmm7

    lea rax, [rsp + 240]
    mov qword ptr [rsp + 176], rax

    mov rcx, rbx
    lea rdx, [rsp]
    lea r8, [rsp + 192]
    call xb9_sysv_amd64_tls_capture_and_invoke

    mov rax, qword ptr [rsp + 192]
    movdqu xmm0, xmmword ptr [rsp + 208]

    add rsp, 224
    pop rbx
    ret
.seh_endproc

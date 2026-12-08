/*
 * XB9-103: Execute one Win64 call from a materialized positional frame.
 *
 * Win64 entry:
 *   RCX = target address
 *   RDX = xb9_sysv_amd64_win64_call_frame *
 *   R8  = xb9_sysv_amd64_win64_return_snapshot *
 *
 * Call-site layout after subtracting 136 bytes:
 *   [RSP + 0..31]    Win64 shadow space
 *   [RSP + 32..127]  twelve 8-byte outgoing stack argument slots
 *   [RSP + 128..135] saved result pointer / alignment padding
 *
 * The frame offsets are guarded by C static assertions in invoke.c.
 * Only volatile GP and XMM registers are used. RSP is 16-byte aligned at
 * the target call site. The .seh directives describe the fixed allocation.
 */

.intel_syntax noprefix
.text
.p2align 4
.globl xb9_sysv_amd64_win64_invoke_frame_asm
.seh_proc xb9_sysv_amd64_win64_invoke_frame_asm
xb9_sysv_amd64_win64_invoke_frame_asm:
    sub rsp, 136
    .seh_stackalloc 136
    .seh_endprologue

    mov r11, rcx
    mov r10, rdx
    mov qword ptr [rsp + 128], r8

    /* Copy all bounded stack slots from the staging image. */
    mov rax, qword ptr [r10 + 144]
    mov qword ptr [rsp + 32], rax
    mov rax, qword ptr [r10 + 152]
    mov qword ptr [rsp + 40], rax
    mov rax, qword ptr [r10 + 160]
    mov qword ptr [rsp + 48], rax
    mov rax, qword ptr [r10 + 168]
    mov qword ptr [rsp + 56], rax
    mov rax, qword ptr [r10 + 176]
    mov qword ptr [rsp + 64], rax
    mov rax, qword ptr [r10 + 184]
    mov qword ptr [rsp + 72], rax
    mov rax, qword ptr [r10 + 192]
    mov qword ptr [rsp + 80], rax
    mov rax, qword ptr [r10 + 200]
    mov qword ptr [rsp + 88], rax
    mov rax, qword ptr [r10 + 208]
    mov qword ptr [rsp + 96], rax
    mov rax, qword ptr [r10 + 216]
    mov qword ptr [rsp + 104], rax
    mov rax, qword ptr [r10 + 224]
    mov qword ptr [rsp + 112], rax
    mov rax, qword ptr [r10 + 232]
    mov qword ptr [rsp + 120], rax

    /* Load the first four positional Windows GP and XMM argument registers. */
    mov rcx, qword ptr [r10]
    mov rdx, qword ptr [r10 + 8]
    mov r8, qword ptr [r10 + 16]
    mov r9, qword ptr [r10 + 24]
    movdqu xmm0, xmmword ptr [r10 + 32]
    movdqu xmm1, xmmword ptr [r10 + 48]
    movdqu xmm2, xmmword ptr [r10 + 64]
    movdqu xmm3, xmmword ptr [r10 + 80]

    call r11

    /* Preserve both possible scalar return banks without interpreting them. */
    mov r10, qword ptr [rsp + 128]
    mov qword ptr [r10], rax
    movdqu xmmword ptr [r10 + 16], xmm0

    add rsp, 136
    ret
.seh_endproc

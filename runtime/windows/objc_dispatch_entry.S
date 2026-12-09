/*
 * XB9-124: Signature-agnostic x86_64 SysV Objective-C dispatch gateway.
 *
 * R10 contains an immutable xb9_objc_dispatch_binding supplied by the W^X
 * entry stub. The gateway snapshots all six SysV GP argument registers,
 * XMM0..XMM7 (low 128 bits), and RAX/AL, calls the resolver with Win64 ABI,
 * then restores the original guest call state, substitutes the canonical SEL,
 * and tail-jumps to the selected IMP.
 *
 * The original RSP/return address and stack arguments are never rewritten.
 * AVX upper halves and exception propagation across this boundary are not
 * covered by this prototype.
 */

.intel_syntax noprefix
.text
.p2align 4
.globl xb9_objc_dispatch_entry_gateway
.seh_proc xb9_objc_dispatch_entry_gateway
xb9_objc_dispatch_entry_gateway:
    /* Entry RSP is 8 mod 16; 264 bytes make the helper call aligned. */
    sub rsp, 264
    .seh_stackalloc 264
    .seh_endprologue

    /* Preserve RAX before using it to form Win64 stack arguments. */
    mov qword ptr [rsp + 48], rax
    mov qword ptr [rsp + 232], r10
    lea rax, [rsp + 240]
    mov qword ptr [rsp + 32], rax
    lea rax, [rsp + 248]
    mov qword ptr [rsp + 40], rax
    mov qword ptr [rsp + 240], 0
    mov qword ptr [rsp + 248], 0
    mov dword ptr [rsp + 256], 2

    /* Preserve all SysV GP arguments. */
    mov qword ptr [rsp + 56], rdi
    mov qword ptr [rsp + 64], rsi
    mov qword ptr [rsp + 72], rdx
    mov qword ptr [rsp + 80], rcx
    mov qword ptr [rsp + 88], r8
    mov qword ptr [rsp + 96], r9

    /* Preserve every baseline SysV vector argument register. */
    movdqu xmmword ptr [rsp + 104], xmm0
    movdqu xmmword ptr [rsp + 120], xmm1
    movdqu xmmword ptr [rsp + 136], xmm2
    movdqu xmmword ptr [rsp + 152], xmm3
    movdqu xmmword ptr [rsp + 168], xmm4
    movdqu xmmword ptr [rsp + 184], xmm5
    movdqu xmmword ptr [rsp + 200], xmm6
    movdqu xmmword ptr [rsp + 216], xmm7

    /* Win64: RCX=binding, RDX=original RDI, R8=original RSI,
     * R9=status*, fifth stack arg=out_guest_receiver*,
     * sixth stack arg=out_canonical_selector*. */
    mov rcx, qword ptr [rsp + 232]
    mov rdx, qword ptr [rsp + 56]
    mov r8, qword ptr [rsp + 64]
    lea r9, [rsp + 256]
    call xb9_objc_dispatch_resolve_win64

    /* Keep the selected guest IMP and outputs across register restoration. */
    mov r11, rax
    mov r10, qword ptr [rsp + 240]
    cmp dword ptr [rsp + 256], 0
    jne .Ldispatch_nil_or_error
    test r11, r11
    jz .Ldispatch_nil_or_error

    movdqu xmm0, xmmword ptr [rsp + 104]
    movdqu xmm1, xmmword ptr [rsp + 120]
    movdqu xmm2, xmmword ptr [rsp + 136]
    movdqu xmm3, xmmword ptr [rsp + 152]
    movdqu xmm4, xmmword ptr [rsp + 168]
    movdqu xmm5, xmmword ptr [rsp + 184]
    movdqu xmm6, xmmword ptr [rsp + 200]
    movdqu xmm7, xmmword ptr [rsp + 216]

    mov rax, qword ptr [rsp + 48]
    mov rdi, r10
    mov rsi, qword ptr [rsp + 248]
    mov rdx, qword ptr [rsp + 72]
    mov rcx, qword ptr [rsp + 80]
    mov r8, qword ptr [rsp + 88]
    mov r9, qword ptr [rsp + 96]

    add rsp, 264
    jmp r11

.Ldispatch_nil_or_error:
    /* This prototype's nil/error return contract is scalar zero only. */
    xor eax, eax
    xor edx, edx
    pxor xmm0, xmm0
    pxor xmm1, xmm1
    add rsp, 264
    ret
.seh_endproc

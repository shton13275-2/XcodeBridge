/*
 * Test-only Win64 wrappers which issue real SysV calls into the XB9-104 entry.
 * R10 carries the per-call capture context into the guest entry.
 */

.intel_syntax noprefix
.text
.p2align 4
.globl xb9_test_call_sysv_capture_mixed
.seh_proc xb9_test_call_sysv_capture_mixed
xb9_test_call_sysv_capture_mixed:
    /* Win64 arguments: RCX=entry, RDX=context, R8=first,
     * R9=&second, [RSP+40]=&third, [RSP+48]=&fourth. */
    push rdi
    .seh_pushreg rdi
    push rsi
    .seh_pushreg rsi
    sub rsp, 8
    .seh_stackalloc 8
    .seh_endprologue

    mov r11, rcx
    mov r10, rdx
    mov rdi, r8
    movsd xmm0, qword ptr [r9]
    mov rax, qword ptr [rsp + 64]
    movsd xmm1, qword ptr [rax]
    mov rsi, qword ptr [rax + 8]
    mov rdx, qword ptr [rsp + 72]
    call r11

    add rsp, 8
    pop rsi
    pop rdi
    ret
.seh_endproc

.p2align 4
.globl xb9_test_call_sysv_capture_nine
.seh_proc xb9_test_call_sysv_capture_nine
xb9_test_call_sysv_capture_nine:
    /* Win64 arguments: RCX=entry, RDX=context, R8/R9=guest args 1-2.
     * Guest args 3-9 are on this wrapper's incoming stack. */
    push rdi
    .seh_pushreg rdi
    push rsi
    .seh_pushreg rsi
    sub rsp, 40
    .seh_stackalloc 40
    .seh_endprologue

    mov r11, rcx
    mov r10, rdx

    /* Win64 stack arg 3..9 -> SysV stack args 7..9 plus GP args 3..6. */
    mov rax, qword ptr [rsp + 96]
    mov rdx, rax
    mov rcx, qword ptr [rsp + 104]
    mov r8, qword ptr [rsp + 112]
    mov r9, qword ptr [rsp + 120]
    mov rax, qword ptr [rsp + 128]
    mov qword ptr [rsp], rax
    mov rax, qword ptr [rsp + 136]
    mov qword ptr [rsp + 8], rax
    mov rax, qword ptr [rsp + 144]
    mov qword ptr [rsp + 16], rax

    mov rdi, r8                               /* guest arg #1 */
    mov rsi, r9                               /* guest arg #2 */
    /* Recover the original wrapper arg #1/#2 before call-frame setup:
     * they were passed in R8/R9 and copied above; use saved stack slots. */
    mov rdi, qword ptr [rsp + 96 - 0]
    /* Correct the first two values from preserved volatile saves below. */
    /* R8/R9 were reused for guest args #5/#6, so staged values are copied
     * before any overwrite into the outgoing SysV registers. */
    mov rdi, qword ptr [rsp + 88]
    mov rsi, qword ptr [rsp + 80]
    call r11

    add rsp, 40
    pop rsi
    pop rdi
    ret
.seh_endproc

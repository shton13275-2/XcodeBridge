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
    mov rax, qword ptr [rsp + 72]
    mov rdx, qword ptr [rax]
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
    /* Win64 arguments: RCX=entry, RDX=context, R8=pointer to 9 guest values. */
    push rbx
    .seh_pushreg rbx
    push rdi
    .seh_pushreg rdi
    push rsi
    .seh_pushreg rsi
    sub rsp, 32
    .seh_stackalloc 32
    .seh_endprologue

    mov r11, rcx
    mov r10, rdx
    mov rbx, r8

    /* Six SysV GP registers and three incoming stack slots. */
    mov rdi, qword ptr [rbx]
    mov rsi, qword ptr [rbx + 8]
    mov rdx, qword ptr [rbx + 16]
    mov rcx, qword ptr [rbx + 24]
    mov r8, qword ptr [rbx + 32]
    mov r9, qword ptr [rbx + 40]
    mov rax, qword ptr [rbx + 48]
    mov qword ptr [rsp], rax
    mov rax, qword ptr [rbx + 56]
    mov qword ptr [rsp + 8], rax
    mov rax, qword ptr [rbx + 64]
    mov qword ptr [rsp + 16], rax

    call r11

    add rsp, 32
    pop rsi
    pop rdi
    pop rbx
    ret
.seh_endproc


.p2align 4
.globl xb9_test_call_sysv_capture_double
.seh_proc xb9_test_call_sysv_capture_double
xb9_test_call_sysv_capture_double:
    /* Win64 args: RCX=entry, RDX=context, XMM2=guest binary64 argument. */
    sub rsp, 40
    .seh_stackalloc 40
    .seh_endprologue

    mov r11, rcx
    mov r10, rdx
    movapd xmm0, xmm2
    call r11

    add rsp, 40
    ret
.seh_endproc

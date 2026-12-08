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


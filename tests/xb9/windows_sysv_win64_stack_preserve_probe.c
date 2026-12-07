extern int puts(const char *text);
typedef unsigned long long xb9_u64;
#define XB9_SYSV_ABI __attribute__((sysv_abi))
#define XB9_WIN64_ABI __attribute__((ms_abi))
#define XB9_NOINLINE __attribute__((noinline))
#define XB9_NAKED __attribute__((naked))
typedef void (XB9_SYSV_ABI *xb9_sysv_void_fn)(void);
typedef xb9_u64 (XB9_SYSV_ABI *xb9_sysv_u64_fn)(void);
typedef xb9_u64 (XB9_WIN64_ABI *xb9_win64_u64_fn)(void);

/* SysV permits these registers to be clobbered by a called guest routine. */
static void XB9_SYSV_ABI XB9_NOINLINE xb9_guest_clobber_win64_nonvolatile(void) {
    __asm__ volatile(
        "mov $11, %%rdi\n\t" "mov $12, %%rsi\n\t"
        "pxor %%xmm6, %%xmm6\n\t" "pxor %%xmm7, %%xmm7\n\t"
        "pxor %%xmm8, %%xmm8\n\t" "pxor %%xmm9, %%xmm9\n\t"
        "pxor %%xmm10, %%xmm10\n\t" "pxor %%xmm11, %%xmm11\n\t"
        "pxor %%xmm12, %%xmm12\n\t" "pxor %%xmm13, %%xmm13\n\t"
        "pxor %%xmm14, %%xmm14\n\t" "pxor %%xmm15, %%xmm15\n\t"
        ::: "rdi", "rsi", "xmm6", "xmm7", "xmm8", "xmm9",
            "xmm10", "xmm11", "xmm12", "xmm13", "xmm14", "xmm15", "memory");
}

/* The Windows caller keeps values live in registers that SysV may destroy.
 * The compiler-generated cross-ABI call must preserve those values. */
static int XB9_WIN64_ABI XB9_NOINLINE xb9_check_win64_nonvolatile(
    xb9_sysv_void_fn guest) {
    register xb9_u64 rdi_value __asm__("rdi") = 101u;
    register xb9_u64 rsi_value __asm__("rsi") = 202u;
    register double xmm6_value __asm__("xmm6") = 6.25;
    register double xmm7_value __asm__("xmm7") = 7.25;
    register double xmm8_value __asm__("xmm8") = 8.25;
    register double xmm9_value __asm__("xmm9") = 9.25;
    register double xmm10_value __asm__("xmm10") = 10.25;
    register double xmm11_value __asm__("xmm11") = 11.25;
    register double xmm12_value __asm__("xmm12") = 12.25;
    register double xmm13_value __asm__("xmm13") = 13.25;
    register double xmm14_value __asm__("xmm14") = 14.25;
    register double xmm15_value __asm__("xmm15") = 15.25;
    __asm__ volatile("" : "+r"(rdi_value), "+r"(rsi_value),
                     "+x"(xmm6_value), "+x"(xmm7_value), "+x"(xmm8_value),
                     "+x"(xmm9_value), "+x"(xmm10_value), "+x"(xmm11_value),
                     "+x"(xmm12_value), "+x"(xmm13_value), "+x"(xmm14_value),
                     "+x"(xmm15_value));
    guest();
    __asm__ volatile("" : "+r"(rdi_value), "+r"(rsi_value),
                     "+x"(xmm6_value), "+x"(xmm7_value), "+x"(xmm8_value),
                     "+x"(xmm9_value), "+x"(xmm10_value), "+x"(xmm11_value),
                     "+x"(xmm12_value), "+x"(xmm13_value), "+x"(xmm14_value),
                     "+x"(xmm15_value));
    return rdi_value == 101u && rsi_value == 202u &&
           xmm6_value == 6.25 && xmm7_value == 7.25 &&
           xmm8_value == 8.25 && xmm9_value == 9.25 &&
           xmm10_value == 10.25 && xmm11_value == 11.25 &&
           xmm12_value == 12.25 && xmm13_value == 13.25 &&
           xmm14_value == 14.25 && xmm15_value == 15.25;
}

/* Both ABIs enter with RSP == 8 mod 16 after the return address is pushed. */
static xb9_u64 XB9_SYSV_ABI XB9_NAKED xb9_guest_stack_alignment(void) {
    __asm__("movq %rsp, %rax\n\tandq $15, %rax\n\tretq");
}

/* A Windows x64 caller must reserve 32 bytes of home/shadow space. This
 * leaf callback checks entry alignment and writes/reads all four slots. */
static xb9_u64 XB9_WIN64_ABI XB9_NAKED xb9_host_shadow_space_probe(void) {
    __asm__(
        "movq %rsp, %r10\n\tandq $15, %r10\n\tcmpq $8, %r10\n\tjne 1f\n\t"
        "movabsq $0x1122334455667788, %rax\n\tmovq %rax, 8(%rsp)\n\t"
        "movabsq $0x2233445566778899, %rax\n\tmovq %rax, 16(%rsp)\n\t"
        "movabsq $0x33445566778899aa, %rax\n\tmovq %rax, 24(%rsp)\n\t"
        "movabsq $0x445566778899aabb, %rax\n\tmovq %rax, 32(%rsp)\n\t"
        "movabsq $0x1122334455667788, %rax\n\tcmpq %rax, 8(%rsp)\n\tjne 1f\n\t"
        "movabsq $0x2233445566778899, %rax\n\tcmpq %rax, 16(%rsp)\n\tjne 1f\n\t"
        "movabsq $0x33445566778899aa, %rax\n\tcmpq %rax, 24(%rsp)\n\tjne 1f\n\t"
        "movabsq $0x445566778899aabb, %rax\n\tcmpq %rax, 32(%rsp)\n\tjne 1f\n\t"
        "movl $1, %eax\n\tretq\n\t"
        "1: xorl %eax, %eax\n\tretq");
}

/* A SysV guest calling a Windows callback must supply shadow space and use
 * the Windows callee-entry stack alignment. */
static xb9_u64 XB9_SYSV_ABI XB9_NOINLINE xb9_guest_call_host_probe(
    xb9_win64_u64_fn callback) {
    return callback();
}

int main(void) {
    xb9_sysv_u64_fn guest_alignment = xb9_guest_stack_alignment;
    const xb9_u64 guest_rsp_mod16 = guest_alignment();
    const xb9_u64 host_shadow_result =
        xb9_guest_call_host_probe(xb9_host_shadow_space_probe);
    if (guest_rsp_mod16 != 8u) return 1;
    if (host_shadow_result != 1u) return 2;
    if (!xb9_check_win64_nonvolatile(xb9_guest_clobber_win64_nonvolatile))
        return 3;
    if (puts("XB9_76_SYSV_WIN64_STACK_PRESERVE_OK") < 0) return 4;
    return 0;
}

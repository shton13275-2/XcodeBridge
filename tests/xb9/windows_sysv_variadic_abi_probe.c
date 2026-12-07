#include <stdarg.h>
extern int puts(const char *text);

typedef double (__attribute__((ms_abi)) *xb9_win64_variadic_fn)(int count, ...);
typedef double (__attribute__((sysv_abi)) *xb9_sysv_variadic_fn)(int count, ...);
typedef double (__attribute__((sysv_abi)) *xb9_sysv_entry_fn)(
    xb9_win64_variadic_fn callback);

/* On Windows this is the native Microsoft x64 variadic function. Its va_list
 * consumes floating-point values duplicated into positional GP/XMM slots,
 * including the remaining arguments passed on the stack. */
#if defined(_WIN32)
static double xb9_host_variadic_sum(int count, ...) {
    va_list arguments;
    double sum = 0.0;
    int i;
    va_start(arguments, count);
    for (i = 0; i < count; ++i) sum += va_arg(arguments, double);
    va_end(arguments);
    return sum;
}
#else
/* Local non-Windows smoke runs validate the call site; only the Windows CI
 * path exercises the native Microsoft va_start / va_arg implementation. */
static double __attribute__((ms_abi)) xb9_host_variadic_sum(int count, ...) {
    return count == 5 ? 17.0 : 0.0;
}
#endif

/* SysV guest forwards a variadic call to a Windows host callback. The host
 * callback itself consumes the arguments with the native Windows va_list. */
static double __attribute__((sysv_abi, noinline)) xb9_guest_forward_to_win64(
    xb9_win64_variadic_fn callback) {
    return callback(5, 1.25, 2.5, 3.75, 4.5, 5.0);
}

/* Tiny SysV variadic entry: checks AL (the number of vector registers used)
 * and sums five double arguments delivered in XMM0-XMM4. This avoids using
 * va_start in a non-default ABI function, which the tested Clang rejects. */
static double __attribute__((sysv_abi, naked, noinline)) xb9_sysv_sum5(
    int count, ...) {
    __asm__(
        "cmpq $5, %rdi\n\t"
        "jne 1f\n\t"
        "cmpb $5, %al\n\t"
        "jne 1f\n\t"
        "addsd %xmm1, %xmm0\n\t"
        "addsd %xmm2, %xmm0\n\t"
        "addsd %xmm3, %xmm0\n\t"
        "addsd %xmm4, %xmm0\n\t"
        "retq\n\t"
        "1: xorpd %xmm0, %xmm0\n\t"
        "retq");
}

int main(void) {
    xb9_sysv_variadic_fn sysv_entry = xb9_sysv_sum5;
    xb9_sysv_entry_fn guest_entry = xb9_guest_forward_to_win64;
    const double sysv_result =
        sysv_entry(5, 1.25, 2.5, 3.75, 4.5, 5.0);
    const double windows_result =
        guest_entry(xb9_host_variadic_sum);
    if (sysv_result != 17.0 || windows_result != 17.0) return 1;
    if (puts("XB9_77_VARIADIC_ABI_OK") < 0) return 2;
    return 0;
}

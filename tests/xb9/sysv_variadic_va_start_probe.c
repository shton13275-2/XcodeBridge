#include <stdarg.h>

/* Capability-negative fixture: the current Windows-target Clang cannot
 * form a SysV va_list inside a function using the alternate sysv_abi. */
__attribute__((sysv_abi)) double xb9_sysv_va_start_probe(int count, ...) {
    va_list arguments;
    double value;
    va_start(arguments, count);
    value = va_arg(arguments, double);
    va_end(arguments);
    return value;
}

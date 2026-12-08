#include "long_double_thunk_manager.h"

#include <stdint.h>
#include <stdio.h>
#include <windows.h>

double XB9_WIN64_ABI xb9_windows_double_callback(double value) {
    return value;
}

static volatile unsigned callback_a_calls = 0u;
static volatile unsigned callback_b_calls = 0u;

typedef uintptr_t (XB9_SYSV_ABI *xb9_sysv_mixed_entry)(
    uintptr_t first, double second, uintptr_t third);

extern uintptr_t __cdecl xb9_test_call_sysv_pointer_double_pointer_entry_win64(
    void *entry_point, uintptr_t first, double second, uintptr_t third);

static uintptr_t xb9_mixed_result(
    uintptr_t seed, uintptr_t first, double second, uintptr_t third) {
    return seed ^ (first + (uintptr_t)(second * 8.0)) ^
           (third * (uintptr_t)17u);
}

uintptr_t XB9_WIN64_ABI xb9_mixed_callback_a(
    uintptr_t first, double second, uintptr_t third) {
    ++callback_a_calls;
    return xb9_mixed_result((uintptr_t)UINT64_C(0x1122334455667788),
                            first, second, third);
}

uintptr_t XB9_WIN64_ABI xb9_mixed_callback_b(
    uintptr_t first, double second, uintptr_t third) {
    ++callback_b_calls;
    return xb9_mixed_result((uintptr_t)UINT64_C(0x8877665544332211),
                            first, second, third);
}

static int test_invalid_arguments(void) {
    xb9_sysv_pointer_double_pointer_thunk thunk = {0};
    if (xb9_sysv_pointer_double_pointer_thunk_create(NULL, &thunk) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    if (thunk.entry_point != NULL || thunk.allocation_base != NULL ||
        thunk.allocation_size != 0u)
        return 0;
    if (xb9_sysv_pointer_double_pointer_thunk_create(
            xb9_mixed_callback_a, NULL) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    return xb9_sysv_pointer_double_pointer_thunk_destroy(&thunk) ==
           XB9_LONG_DOUBLE_THUNK_OK;
}

static int test_mixed_register_translation(void) {
    xb9_sysv_pointer_double_pointer_thunk thunk_a = {0};
    xb9_sysv_pointer_double_pointer_thunk thunk_b = {0};
    MEMORY_BASIC_INFORMATION info;
    xb9_sysv_mixed_entry entry_a;
    const uintptr_t first = (uintptr_t)UINT64_C(0x0123456789ABCDEF);
    const double second = 13.25; /* exactly representable; *8.0 is integral */
    const uintptr_t third = (uintptr_t)UINT64_C(0xFEDCBA9876543210);
    uintptr_t result_a, result_b;
    void *page_a = NULL, *page_b = NULL;
    int ok = 0;

    if (xb9_sysv_pointer_double_pointer_thunk_create(
            xb9_mixed_callback_a, &thunk_a) != XB9_LONG_DOUBLE_THUNK_OK)
        goto cleanup;
    if (xb9_sysv_pointer_double_pointer_thunk_create(
            xb9_mixed_callback_b, &thunk_b) != XB9_LONG_DOUBLE_THUNK_OK)
        goto cleanup;
    if (thunk_a.entry_point == NULL || thunk_b.entry_point == NULL ||
        thunk_a.entry_point == thunk_b.entry_point)
        goto cleanup;
    page_a = thunk_a.entry_point;
    page_b = thunk_b.entry_point;

    if (VirtualQuery(page_a, &info, sizeof(info)) == 0u ||
        info.State != MEM_COMMIT || info.Protect != PAGE_EXECUTE_READ)
        goto cleanup;
    if (VirtualQuery(page_b, &info, sizeof(info)) == 0u ||
        info.State != MEM_COMMIT || info.Protect != PAGE_EXECUTE_READ)
        goto cleanup;

    entry_a = (xb9_sysv_mixed_entry)thunk_a.entry_point;
    callback_a_calls = 0u;
    callback_b_calls = 0u;

    /* The typed function pointer forces SysV RDI/XMM0/RSI argument classes. */
    result_a = entry_a(first, second, third);
    if (result_a != xb9_mixed_result(
            (uintptr_t)UINT64_C(0x1122334455667788), first, second, third) ||
        callback_a_calls != 1u || callback_b_calls != 0u)
        goto cleanup;

    /* Also issue the same guest call from a Win64 wrapper via assembly. */
    result_b = xb9_test_call_sysv_pointer_double_pointer_entry_win64(
        page_b, first, second, third);
    if (result_b != xb9_mixed_result(
            (uintptr_t)UINT64_C(0x8877665544332211), first, second, third) ||
        callback_a_calls != 1u || callback_b_calls != 1u)
        goto cleanup;

    ok = 1;
cleanup:
    if (xb9_sysv_pointer_double_pointer_thunk_destroy(&thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    if (xb9_sysv_pointer_double_pointer_thunk_destroy(&thunk_b) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    if (thunk_a.entry_point != NULL || thunk_a.allocation_base != NULL ||
        thunk_b.entry_point != NULL || thunk_b.allocation_base != NULL ||
        thunk_a.allocation_size != 0u || thunk_b.allocation_size != 0u)
        ok = 0;
    if (page_a != NULL &&
        (VirtualQuery(page_a, &info, sizeof(info)) == 0u ||
         info.State != MEM_FREE))
        ok = 0;
    if (page_b != NULL &&
        (VirtualQuery(page_b, &info, sizeof(info)) == 0u ||
         info.State != MEM_FREE))
        ok = 0;
    return ok;
}

int main(void) {
    if (!test_invalid_arguments()) return 1;
    if (!test_mixed_register_translation()) return 2;
    puts("XB9_94_MIXED_INTEGER_SSE_THUNK_OK");
    puts("XB9_94_XMM0_TO_POSITIONAL_XMM1_TRANSLATION_OK");
    puts("XB9_94_PER_SYMBOL_MIXED_CALLBACK_DISPATCH_OK");
    return 0;
}

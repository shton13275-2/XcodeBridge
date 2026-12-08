#include "long_double_thunk_manager.h"

#include <stdint.h>
#include <stdio.h>
#include <windows.h>

/* The shared assembly object also contains the legacy fixed-target thunk. */
double XB9_WIN64_ABI xb9_windows_double_callback(double value) {
    return value;
}

typedef uintptr_t (XB9_SYSV_ABI *xb9_sysv_mixed_aggregate_entry)(
    xb9_sysv_mixed_aggregate_argument value);

extern uintptr_t __cdecl xb9_test_call_sysv_mixed_aggregate_entry_win64(
    void *entry_point, double floating, uintptr_t integer);

static volatile unsigned callback_a_calls = 0u;
static volatile unsigned callback_b_calls = 0u;

static uintptr_t xb9_aggregate_result(
    uintptr_t seed, xb9_sysv_mixed_aggregate_argument value) {
    return (seed ^ (uintptr_t)(value.floating * 16.0)) +
           value.integer * (uintptr_t)7u;
}

uintptr_t XB9_WIN64_ABI xb9_mixed_aggregate_callback_a(
    xb9_sysv_mixed_aggregate_argument value) {
    ++callback_a_calls;
    return xb9_aggregate_result((uintptr_t)UINT64_C(0x1122334455667788),
                                value);
}

uintptr_t XB9_WIN64_ABI xb9_mixed_aggregate_callback_b(
    xb9_sysv_mixed_aggregate_argument value) {
    ++callback_b_calls;
    return xb9_aggregate_result((uintptr_t)UINT64_C(0x8877665544332211),
                                value);
}

static int test_invalid_arguments(void) {
    xb9_sysv_mixed_aggregate_thunk thunk = {0};
    if (xb9_sysv_mixed_aggregate_thunk_create(NULL, &thunk) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    if (thunk.entry_point != NULL || thunk.allocation_base != NULL ||
        thunk.allocation_size != 0u)
        return 0;
    if (xb9_sysv_mixed_aggregate_thunk_create(
            xb9_mixed_aggregate_callback_a, NULL) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    return xb9_sysv_mixed_aggregate_thunk_destroy(&thunk) ==
           XB9_LONG_DOUBLE_THUNK_OK;
}

static int test_mixed_aggregate_argument_translation(void) {
    xb9_sysv_mixed_aggregate_thunk thunk_a = {0};
    xb9_sysv_mixed_aggregate_thunk thunk_b = {0};
    MEMORY_BASIC_INFORMATION info;
    xb9_sysv_mixed_aggregate_entry entry_a;
    const xb9_sysv_mixed_aggregate_argument value = {
        17.25, (uintptr_t)UINT64_C(0xFEDCBA9876543210)
    };
    uintptr_t result_a, result_b;
    void *page_a = NULL, *page_b = NULL;
    int ok = 0;

    if (xb9_sysv_mixed_aggregate_thunk_create(
            xb9_mixed_aggregate_callback_a, &thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        goto cleanup;
    if (xb9_sysv_mixed_aggregate_thunk_create(
            xb9_mixed_aggregate_callback_b, &thunk_b) !=
        XB9_LONG_DOUBLE_THUNK_OK)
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

    /* The compiler emits the SysV aggregate as XMM0 + RDI. */
    entry_a = (xb9_sysv_mixed_aggregate_entry)thunk_a.entry_point;
    callback_a_calls = 0u;
    callback_b_calls = 0u;
    result_a = entry_a(value);
    if (result_a != xb9_aggregate_result(
            (uintptr_t)UINT64_C(0x1122334455667788), value) ||
        callback_a_calls != 1u || callback_b_calls != 0u)
        goto cleanup;

    /* A Win64 caller also constructs the SysV SSE/INTEGER register pair. */
    result_b = xb9_test_call_sysv_mixed_aggregate_entry_win64(
        page_b, value.floating, value.integer);
    if (result_b != xb9_aggregate_result(
            (uintptr_t)UINT64_C(0x8877665544332211), value) ||
        callback_a_calls != 1u || callback_b_calls != 1u)
        goto cleanup;

    ok = 1;
cleanup:
    if (xb9_sysv_mixed_aggregate_thunk_destroy(&thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    if (xb9_sysv_mixed_aggregate_thunk_destroy(&thunk_b) !=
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
    if (!test_mixed_aggregate_argument_translation()) return 2;
    puts("XB9_95_MIXED_SSE_INTEGER_AGGREGATE_THUNK_OK");
    puts("XB9_95_SYSV_XMM0_RDI_TO_WIN64_INDIRECT_RCX_OK");
    puts("XB9_95_ALIGNED_TEMPORARY_PER_SYMBOL_DISPATCH_OK");
    return 0;
}

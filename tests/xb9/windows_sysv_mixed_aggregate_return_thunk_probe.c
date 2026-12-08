#include "long_double_thunk_manager.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

/* The shared assembly source also exports an older fixed-target helper. */
double XB9_WIN64_ABI xb9_windows_double_callback(double value) {
    return value;
}

typedef xb9_sysv_mixed_aggregate_argument (XB9_SYSV_ABI
    *xb9_sysv_mixed_aggregate_return_entry)(void);

static volatile unsigned callback_a_calls = 0u;
static volatile unsigned callback_b_calls = 0u;

static const xb9_sysv_mixed_aggregate_argument callback_a_value = {
    21.5, (uintptr_t)UINT64_C(0x1122334455667788)
};
static const xb9_sysv_mixed_aggregate_argument callback_b_value = {
    -7.25, (uintptr_t)UINT64_C(0x8877665544332211)
};

xb9_sysv_mixed_aggregate_argument XB9_WIN64_ABI
xb9_mixed_aggregate_return_callback_a(void) {
    ++callback_a_calls;
    return callback_a_value;
}

xb9_sysv_mixed_aggregate_argument XB9_WIN64_ABI
xb9_mixed_aggregate_return_callback_b(void) {
    ++callback_b_calls;
    return callback_b_value;
}

static int same_aggregate(
    xb9_sysv_mixed_aggregate_argument left,
    xb9_sysv_mixed_aggregate_argument right) {
    uint64_t left_bits = 0u, right_bits = 0u;
    memcpy(&left_bits, &left.floating, sizeof(left_bits));
    memcpy(&right_bits, &right.floating, sizeof(right_bits));
    return left_bits == right_bits && left.integer == right.integer;
}

/* This helper itself uses SysV and makes a second compiler-generated SysV call. */
static uintptr_t XB9_SYSV_ABI xb9_call_return_entry_from_sysv(
    xb9_sysv_mixed_aggregate_return_entry entry) {
    xb9_sysv_mixed_aggregate_argument value = entry();
    uint64_t floating_bits = 0u;
    memcpy(&floating_bits, &value.floating, sizeof(floating_bits));
    return (uintptr_t)floating_bits ^ value.integer;
}

static uintptr_t aggregate_fingerprint(
    xb9_sysv_mixed_aggregate_argument value) {
    uint64_t floating_bits = 0u;
    memcpy(&floating_bits, &value.floating, sizeof(floating_bits));
    return (uintptr_t)floating_bits ^ value.integer;
}

static int test_invalid_arguments(void) {
    xb9_sysv_mixed_aggregate_return_thunk thunk = {0};
    if (xb9_sysv_mixed_aggregate_return_thunk_create(NULL, &thunk) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    if (thunk.entry_point != NULL || thunk.allocation_base != NULL ||
        thunk.allocation_size != 0u)
        return 0;
    if (xb9_sysv_mixed_aggregate_return_thunk_create(
            xb9_mixed_aggregate_return_callback_a, NULL) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    return xb9_sysv_mixed_aggregate_return_thunk_destroy(&thunk) ==
           XB9_LONG_DOUBLE_THUNK_OK;
}

static int test_mixed_aggregate_return_translation(void) {
    xb9_sysv_mixed_aggregate_return_thunk thunk_a = {0};
    xb9_sysv_mixed_aggregate_return_thunk thunk_b = {0};
    MEMORY_BASIC_INFORMATION info;
    xb9_sysv_mixed_aggregate_return_entry entry_a, entry_b;
    xb9_sysv_mixed_aggregate_argument result_a;
    uintptr_t result_b;
    void *page_a = NULL, *page_b = NULL;
    int ok = 0;

    if (xb9_sysv_mixed_aggregate_return_thunk_create(
            xb9_mixed_aggregate_return_callback_a, &thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        goto cleanup;
    if (xb9_sysv_mixed_aggregate_return_thunk_create(
            xb9_mixed_aggregate_return_callback_b, &thunk_b) !=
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

    entry_a = (xb9_sysv_mixed_aggregate_return_entry)page_a;
    entry_b = (xb9_sysv_mixed_aggregate_return_entry)page_b;
    callback_a_calls = 0u;
    callback_b_calls = 0u;

    /* A Win64 caller invokes a SysV entry and receives its XMM0 + RAX result. */
    result_a = entry_a();
    if (!same_aggregate(result_a, callback_a_value) ||
        callback_a_calls != 1u || callback_b_calls != 0u)
        goto cleanup;

    /* A SysV caller also invokes the second entry and observes both fields. */
    result_b = xb9_call_return_entry_from_sysv(entry_b);
    if (result_b != aggregate_fingerprint(callback_b_value) ||
        callback_a_calls != 1u || callback_b_calls != 1u)
        goto cleanup;

    ok = 1;
cleanup:
    if (xb9_sysv_mixed_aggregate_return_thunk_destroy(&thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    if (xb9_sysv_mixed_aggregate_return_thunk_destroy(&thunk_b) !=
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
    if (!test_mixed_aggregate_return_translation()) return 2;
    puts("XB9_96_MIXED_AGGREGATE_RETURN_THUNK_OK");
    puts("XB9_96_WIN64_SRET_TO_SYSV_XMM0_RAX_RETURN_OK");
    puts("XB9_96_WIN64_AND_SYSV_CALLERS_PER_SYMBOL_DISPATCH_OK");
    return 0;
}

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
    *xb9_sysv_mixed_aggregate_roundtrip_entry)(
        xb9_sysv_mixed_aggregate_argument value);

static volatile unsigned callback_a_calls = 0u;
static volatile unsigned callback_b_calls = 0u;
static xb9_sysv_mixed_aggregate_argument callback_a_last_input;
static xb9_sysv_mixed_aggregate_argument callback_b_last_input;

static const uintptr_t CALLBACK_A_XOR =
    (uintptr_t)UINT64_C(0xA1B2C3D4E5F60718);
static const uintptr_t CALLBACK_B_ADD =
    (uintptr_t)UINT64_C(0x1029384756ABCDEF);

xb9_sysv_mixed_aggregate_argument XB9_WIN64_ABI
xb9_mixed_aggregate_roundtrip_callback_a(
    xb9_sysv_mixed_aggregate_argument value) {
    xb9_sysv_mixed_aggregate_argument result;
    ++callback_a_calls;
    callback_a_last_input = value;
    result.floating = value.floating * 2.0 + 1.25;
    result.integer = value.integer ^ CALLBACK_A_XOR;
    return result;
}

xb9_sysv_mixed_aggregate_argument XB9_WIN64_ABI
xb9_mixed_aggregate_roundtrip_callback_b(
    xb9_sysv_mixed_aggregate_argument value) {
    xb9_sysv_mixed_aggregate_argument result;
    ++callback_b_calls;
    callback_b_last_input = value;
    result.floating = value.floating - 3.5;
    result.integer = value.integer + CALLBACK_B_ADD;
    return result;
}

/* A real SysV caller of a generated SysV entry, compiled as a separate ABI. */
static xb9_sysv_mixed_aggregate_argument XB9_SYSV_ABI
xb9_invoke_roundtrip_from_sysv(
    xb9_sysv_mixed_aggregate_roundtrip_entry entry,
    xb9_sysv_mixed_aggregate_argument value) {
    return entry(value);
}

/* Win64 wrapper that invokes the generated SysV round-trip entry. */
extern uintptr_t XB9_WIN64_ABI
xb9_test_call_sysv_mixed_aggregate_roundtrip_entry_win64(
    void *entry_point, double floating, uintptr_t integer);

static int same_aggregate(
    xb9_sysv_mixed_aggregate_argument left,
    xb9_sysv_mixed_aggregate_argument right) {
    uint64_t left_bits = 0u;
    uint64_t right_bits = 0u;
    memcpy(&left_bits, &left.floating, sizeof(left_bits));
    memcpy(&right_bits, &right.floating, sizeof(right_bits));
    return left_bits == right_bits && left.integer == right.integer;
}

static uintptr_t aggregate_fingerprint(
    xb9_sysv_mixed_aggregate_argument value) {
    uint64_t floating_bits = 0u;
    memcpy(&floating_bits, &value.floating, sizeof(floating_bits));
    return (uintptr_t)floating_bits ^ value.integer;
}

static int test_invalid_arguments(void) {
    xb9_sysv_mixed_aggregate_roundtrip_thunk thunk = {0};
    if (xb9_sysv_mixed_aggregate_roundtrip_thunk_create(NULL, &thunk) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    if (thunk.entry_point != NULL || thunk.allocation_base != NULL ||
        thunk.allocation_size != 0u)
        return 0;
    if (xb9_sysv_mixed_aggregate_roundtrip_thunk_create(
            xb9_mixed_aggregate_roundtrip_callback_a, NULL) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    return xb9_sysv_mixed_aggregate_roundtrip_thunk_destroy(&thunk) ==
           XB9_LONG_DOUBLE_THUNK_OK;
}

static int test_roundtrip_translation(void) {
    xb9_sysv_mixed_aggregate_roundtrip_thunk thunk_a = {0};
    xb9_sysv_mixed_aggregate_roundtrip_thunk thunk_b = {0};
    xb9_sysv_mixed_aggregate_roundtrip_entry entry_a;
    xb9_sysv_mixed_aggregate_roundtrip_entry entry_b;
    xb9_sysv_mixed_aggregate_argument input_a = {
        13.125, (uintptr_t)UINT64_C(0x1122334455667788)
    };
    xb9_sysv_mixed_aggregate_argument input_b = {
        -19.75, (uintptr_t)UINT64_C(0x8877665544332211)
    };
    xb9_sysv_mixed_aggregate_argument expected_a;
    xb9_sysv_mixed_aggregate_argument expected_b;
    xb9_sysv_mixed_aggregate_argument result_a;
    xb9_sysv_mixed_aggregate_argument result_b;
    MEMORY_BASIC_INFORMATION info;
    void *page_a = NULL;
    void *page_b = NULL;
    uintptr_t wrapper_result = 0u;
    int ok = 0;

    expected_a.floating = input_a.floating * 2.0 + 1.25;
    expected_a.integer = input_a.integer ^ CALLBACK_A_XOR;
    expected_b.floating = input_b.floating - 3.5;
    expected_b.integer = input_b.integer + CALLBACK_B_ADD;

    if (xb9_sysv_mixed_aggregate_roundtrip_thunk_create(
            xb9_mixed_aggregate_roundtrip_callback_a, &thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        goto cleanup;
    if (xb9_sysv_mixed_aggregate_roundtrip_thunk_create(
            xb9_mixed_aggregate_roundtrip_callback_b, &thunk_b) !=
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

    entry_a = (xb9_sysv_mixed_aggregate_roundtrip_entry)page_a;
    entry_b = (xb9_sysv_mixed_aggregate_roundtrip_entry)page_b;
    callback_a_calls = 0u;
    callback_b_calls = 0u;

    /* Native Win64 C caller -> SysV thunk -> Win64 aggregate callback. */
    result_a = entry_a(input_a);
    if (!same_aggregate(result_a, expected_a) ||
        !same_aggregate(callback_a_last_input, input_a) ||
        callback_a_calls != 1u || callback_b_calls != 0u)
        goto cleanup;

    /* A SysV caller independently exercises both argument and return classes. */
    result_b = xb9_invoke_roundtrip_from_sysv(entry_b, input_b);
    if (!same_aggregate(result_b, expected_b) ||
        !same_aggregate(callback_b_last_input, input_b) ||
        callback_a_calls != 1u || callback_b_calls != 1u)
        goto cleanup;

    /* Also exercise the explicit Win64 -> SysV test wrapper used by app tests. */
    wrapper_result =
        xb9_test_call_sysv_mixed_aggregate_roundtrip_entry_win64(
            page_a, input_a.floating, input_a.integer);
    if (wrapper_result != aggregate_fingerprint(expected_a) ||
        callback_a_calls != 2u || callback_b_calls != 1u ||
        !same_aggregate(callback_a_last_input, input_a))
        goto cleanup;

    ok = 1;
cleanup:
    if (xb9_sysv_mixed_aggregate_roundtrip_thunk_destroy(&thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    if (xb9_sysv_mixed_aggregate_roundtrip_thunk_destroy(&thunk_b) !=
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
    if (!test_roundtrip_translation()) return 2;
    puts("XB9_97_MIXED_AGGREGATE_ROUNDTRIP_THUNK_OK");
    puts("XB9_97_SYSV_XMM0_RDI_TO_WIN64_RDX_AND_RCXSRET_OK");
    puts("XB9_97_WIN64_AND_SYSV_CALLERS_PER_SYMBOL_DISPATCH_OK");
    puts("XB9_97_WX_PAGE_RELEASE_OK");
    return 0;
}

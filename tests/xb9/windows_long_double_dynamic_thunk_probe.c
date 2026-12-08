#include "long_double_thunk_manager.h"
#include "macho_import_bridge.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

static volatile unsigned callback_a_calls = 0u;
static volatile unsigned callback_b_calls = 0u;

/* Satisfies the legacy XB9-82 fixed thunk symbol in the shared assembly
 * object; this dynamic-manager probe calls only generated per-target stubs. */
double XB9_WIN64_ABI xb9_windows_double_callback(double value) {
    return value;
}

double XB9_WIN64_ABI xb9_dynamic_callback_a(double value) {
    ++callback_a_calls;
    return value * 2.0 + 0.25;
}

double XB9_WIN64_ABI xb9_dynamic_callback_b(double value) {
    ++callback_b_calls;
    return value * 3.0 - 0.5;
}

typedef void (XB9_SYSV_ABI *xb9_sysv_ext80_entry_point)(void);

extern int XB9_SYSV_ABI xb9_test_call_sysv_ext80_unary_entry(
    xb9_sysv_ext80_entry_point entry_point,
    const uint8_t input_ext80[10],
    uint8_t output_ext80[10]);

static void make_ext80(uint64_t significand, uint16_t sign_exponent,
                       uint8_t out[10]) {
    unsigned i;
    for (i = 0u; i < 8u; ++i)
        out[i] = (uint8_t)(significand >> (i * 8u));
    out[8] = (uint8_t)sign_exponent;
    out[9] = (uint8_t)(sign_exponent >> 8u);
}

static int run_entry(xb9_long_double_sysv_ext80_thunk *thunk,
                     uint64_t expected_bits) {
    uint8_t input[10], output[10];
    uint64_t actual_bits = 0u;
    xb9_sysv_ext80_entry_point entry = NULL;

    make_ext80(UINT64_C(0xA000000000000000), 0x3FFFu, input); /* 1.25 */
    if (sizeof(entry) != sizeof(thunk->entry_point)) return 0;
    memcpy(&entry, &thunk->entry_point, sizeof(entry));
    if (entry == NULL) return 0;
    if (xb9_test_call_sysv_ext80_unary_entry(entry, input, output) != 0)
        return 0;
    if (xb9_ext80_to_binary64(output, &actual_bits, NULL) !=
        XB9_LONG_DOUBLE_CONVERT_OK)
        return 0;
    return actual_bits == expected_bits;
}

static int test_two_distinct_callbacks_and_registry(void) {
    xb9_long_double_sysv_ext80_thunk thunk_a = {0};
    xb9_long_double_sysv_ext80_thunk thunk_b = {0};
    xb_macho_import_bridge_entry entries[2];
    xb_macho_import_bridge_registry registry;
    xb9_sysv_ext80_entry_point entry_a = NULL, entry_b = NULL;
    uint64_t selected_a = 0u, selected_b = 0u;
    xb_macho_import_bridge_signature signature =
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_INVALID;
    int ok = 0;

    if (xb9_long_double_sysv_ext80_thunk_create(
            xb9_dynamic_callback_a, &thunk_a) != XB9_LONG_DOUBLE_THUNK_OK)
        goto cleanup;
    if (xb9_long_double_sysv_ext80_thunk_create(
            xb9_dynamic_callback_b, &thunk_b) != XB9_LONG_DOUBLE_THUNK_OK)
        goto cleanup;

    if (thunk_a.entry_point == NULL || thunk_b.entry_point == NULL ||
        thunk_a.entry_point == thunk_b.entry_point)
        goto cleanup;

    /* The emitted code page must be RX, never RWX. */
    {
        MEMORY_BASIC_INFORMATION info;
        if (VirtualQuery(thunk_a.entry_point, &info, sizeof(info)) == 0u ||
            info.Protect != PAGE_EXECUTE_READ)
            goto cleanup;
        if (VirtualQuery(thunk_b.entry_point, &info, sizeof(info)) == 0u ||
            info.Protect != PAGE_EXECUTE_READ)
            goto cleanup;
    }

    entries[0].symbol_name =
        "_xb9_dynamic_long_double_symbol_a";
    entries[0].signature =
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_EXT80_UNARY_TO_BINARY64_UNARY;
    entries[0].guest_abi = XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64;
    entries[0].host_abi = XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64;
    entries[0].bridge_address = (uint64_t)(uintptr_t)thunk_a.entry_point;

    entries[1].symbol_name =
        "_xb9_dynamic_long_double_symbol_b";
    entries[1].signature =
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_EXT80_UNARY_TO_BINARY64_UNARY;
    entries[1].guest_abi = XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64;
    entries[1].host_abi = XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64;
    entries[1].bridge_address = (uint64_t)(uintptr_t)thunk_b.entry_point;

    registry.entries = entries;
    registry.entry_count = 2u;
    if (xb_macho_validate_import_bridge_registry(&registry) !=
        XB_MACHO_IMPORT_BRIDGE_OK)
        goto cleanup;

    if (xb_macho_select_import_bridge(
            &registry, entries[0].symbol_name, UINT64_C(0x40100000),
            &selected_a, &signature) != XB_MACHO_IMPORT_BRIDGE_OK ||
        selected_a != entries[0].bridge_address ||
        signature != entries[0].signature)
        goto cleanup;
    if (xb_macho_select_import_bridge(
            &registry, entries[1].symbol_name, UINT64_C(0x40200000),
            &selected_b, &signature) != XB_MACHO_IMPORT_BRIDGE_OK ||
        selected_b != entries[1].bridge_address ||
        signature != entries[1].signature)
        goto cleanup;
    if (selected_a == selected_b) goto cleanup;

    memcpy(&entry_a, &thunk_a.entry_point, sizeof(entry_a));
    memcpy(&entry_b, &thunk_b.entry_point, sizeof(entry_b));
    callback_a_calls = 0u;
    callback_b_calls = 0u;
    if (!run_entry(&thunk_a, UINT64_C(0x4006000000000000))) goto cleanup;
    if (callback_a_calls != 1u || callback_b_calls != 0u) goto cleanup;
    if (!run_entry(&thunk_b, UINT64_C(0x400A000000000000))) goto cleanup;
    if (callback_a_calls != 1u || callback_b_calls != 1u) goto cleanup;

    ok = entry_a != NULL && entry_b != NULL;
cleanup:
    if (xb9_long_double_sysv_ext80_thunk_destroy(&thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    if (xb9_long_double_sysv_ext80_thunk_destroy(&thunk_b) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    if (thunk_a.entry_point != NULL || thunk_a.allocation_base != NULL ||
        thunk_b.entry_point != NULL || thunk_b.allocation_base != NULL)
        ok = 0;
    if (xb9_long_double_sysv_ext80_thunk_destroy(&thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    return ok;
}

static int test_argument_validation(void) {
    xb9_long_double_sysv_ext80_thunk thunk = {0};
    if (xb9_long_double_sysv_ext80_thunk_create(
            NULL, &thunk) != XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    if (thunk.entry_point != NULL || thunk.allocation_base != NULL ||
        thunk.allocation_size != 0u)
        return 0;
    if (xb9_long_double_sysv_ext80_thunk_create(
            xb9_dynamic_callback_a, NULL) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    return xb9_long_double_sysv_ext80_thunk_destroy(&thunk) ==
           XB9_LONG_DOUBLE_THUNK_OK;
}

int main(void) {
    if (!test_argument_validation()) return 1;
    if (!test_two_distinct_callbacks_and_registry()) return 2;
    puts("XB9_83_DYNAMIC_EXT80_THUNK_MANAGER_OK");
    puts("XB9_83_PER_SYMBOL_CALLBACK_DISPATCH_OK");
    return 0;
}

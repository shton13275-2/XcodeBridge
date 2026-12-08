#include "long_double_thunk_manager.h"
#include "macho_import_bridge.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

/* Satisfies the XB9-82 fixed-target symbol in the shared assembly object. */
double XB9_WIN64_ABI xb9_windows_double_callback(double value) {
    return value;
}

static volatile unsigned callback_a_calls = 0u;
static volatile unsigned callback_b_calls = 0u;

uintptr_t XB9_WIN64_ABI xb9_pointer_quad_callback_a(
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth) {
    ++callback_a_calls;
    return (first ^ UINT64_C(0x1111111111111111)) +
           (second * UINT64_C(3)) +
           (third * UINT64_C(5)) +
           (fourth * UINT64_C(7));
}

uintptr_t XB9_WIN64_ABI xb9_pointer_quad_callback_b(
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth) {
    ++callback_b_calls;
    return (first + UINT64_C(0x1234)) ^
           (second + UINT64_C(0x5678)) ^
           (third + UINT64_C(0x9ABC)) ^
           (fourth + UINT64_C(0xDEF0));
}

extern uintptr_t XB9_SYSV_ABI xb9_test_call_sysv_pointer_quad_entry(
    void *entry_point,
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth);

static int test_validation(void) {
    xb9_sysv_pointer_quad_thunk thunk = {0};
    if (xb9_sysv_pointer_quad_thunk_create(NULL, &thunk) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    if (thunk.entry_point != NULL || thunk.allocation_base != NULL ||
        thunk.allocation_size != 0u)
        return 0;
    if (xb9_sysv_pointer_quad_thunk_create(
            xb9_pointer_quad_callback_a, NULL) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    return xb9_sysv_pointer_quad_thunk_destroy(&thunk) ==
           XB9_LONG_DOUBLE_THUNK_OK;
}

static int test_four_register_mapping_and_dispatch(void) {
    xb9_sysv_pointer_quad_thunk thunk_a = {0};
    xb9_sysv_pointer_quad_thunk thunk_b = {0};
    xb_macho_import_bridge_entry entries[2];
    xb_macho_import_bridge_registry registry;
    xb_macho_import_bridge_signature selected_signature =
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_INVALID;
    uint64_t selected_address_a = 0u, selected_address_b = 0u;
    const uintptr_t first = UINT64_C(0x1122334455667788);
    const uintptr_t second = UINT64_C(0x8877665544332211);
    const uintptr_t third = UINT64_C(0x0F1E2D3C4B5A6978);
    const uintptr_t fourth = UINT64_C(0x78695A4B3C2D1E0F);
    const uintptr_t expected_a =
        (first ^ UINT64_C(0x1111111111111111)) +
        (second * UINT64_C(3)) +
        (third * UINT64_C(5)) +
        (fourth * UINT64_C(7));
    const uintptr_t expected_b =
        (first + UINT64_C(0x1234)) ^
        (second + UINT64_C(0x5678)) ^
        (third + UINT64_C(0x9ABC)) ^
        (fourth + UINT64_C(0xDEF0));
    uintptr_t result_a, result_b;
    int ok = 0;

    if (xb9_sysv_pointer_quad_thunk_create(
            xb9_pointer_quad_callback_a, &thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        goto cleanup;
    if (xb9_sysv_pointer_quad_thunk_create(
            xb9_pointer_quad_callback_b, &thunk_b) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        goto cleanup;
    if (thunk_a.entry_point == NULL || thunk_b.entry_point == NULL ||
        thunk_a.entry_point == thunk_b.entry_point)
        goto cleanup;

    /* W^X: generated entry pages are executable and not writable. */
    {
        MEMORY_BASIC_INFORMATION info;
        if (VirtualQuery(thunk_a.entry_point, &info, sizeof(info)) == 0u ||
            info.State != MEM_COMMIT || info.Protect != PAGE_EXECUTE_READ)
            goto cleanup;
        if (VirtualQuery(thunk_b.entry_point, &info, sizeof(info)) == 0u ||
            info.State != MEM_COMMIT || info.Protect != PAGE_EXECUTE_READ)
            goto cleanup;
    }

    entries[0].symbol_name = "_xb9_pointer_quad_symbol_a";
    entries[0].signature = XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_QUAD;
    entries[0].guest_abi = XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64;
    entries[0].host_abi = XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64;
    entries[0].bridge_address = (uint64_t)(uintptr_t)thunk_a.entry_point;

    entries[1].symbol_name = "_xb9_pointer_quad_symbol_b";
    entries[1].signature = XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_QUAD;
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
            &selected_address_a, &selected_signature) !=
            XB_MACHO_IMPORT_BRIDGE_OK ||
        selected_address_a != entries[0].bridge_address ||
        selected_signature != XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_QUAD)
        goto cleanup;
    if (xb_macho_select_import_bridge(
            &registry, entries[1].symbol_name, UINT64_C(0x40200000),
            &selected_address_b, &selected_signature) !=
            XB_MACHO_IMPORT_BRIDGE_OK ||
        selected_address_b != entries[1].bridge_address ||
        selected_signature != XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_QUAD)
        goto cleanup;
    if (selected_address_a == selected_address_b) goto cleanup;

    callback_a_calls = 0u;
    callback_b_calls = 0u;
    result_a = xb9_test_call_sysv_pointer_quad_entry(
        thunk_a.entry_point, first, second, third, fourth);
    if (result_a != expected_a ||
        callback_a_calls != 1u || callback_b_calls != 0u)
        goto cleanup;

    result_b = xb9_test_call_sysv_pointer_quad_entry(
        thunk_b.entry_point, first, second, third, fourth);
    if (result_b != expected_b ||
        callback_a_calls != 1u || callback_b_calls != 1u)
        goto cleanup;

    ok = 1;
cleanup:
    if (xb9_sysv_pointer_quad_thunk_destroy(&thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    if (xb9_sysv_pointer_quad_thunk_destroy(&thunk_b) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    if (thunk_a.entry_point != NULL || thunk_a.allocation_base != NULL ||
        thunk_b.entry_point != NULL || thunk_b.allocation_base != NULL)
        ok = 0;
    if (xb9_sysv_pointer_quad_thunk_destroy(&thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    return ok;
}

int main(void) {
    if (!test_validation()) return 1;
    if (!test_four_register_mapping_and_dispatch()) return 2;
    puts("XB9_90_SYSV_POINTER_QUAD_THUNK_OK");
    puts("XB9_90_RDI_RSI_RDX_RCX_TO_RCX_RDX_R8_R9_CALL_OK");
    puts("XB9_90_PER_SYMBOL_POINTER_QUAD_DISPATCH_OK");
    return 0;
}

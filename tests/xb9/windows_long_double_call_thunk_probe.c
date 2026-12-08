#include "long_double_callback_bridge.h"
#include "macho_import_bridge.h"

#include <stdio.h>
#include <string.h>

static volatile unsigned callback_calls = 0u;

double XB9_WIN64_ABI xb9_windows_double_callback(double value) {
    ++callback_calls;
    return value * 2.0 + 0.25;
}

extern void xb9_sysv_ext80_unary_double_thunk(void);
extern int XB9_SYSV_ABI xb9_test_call_sysv_ext80_unary(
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

static int test_exact_guest_call(void) {
    uint8_t input[10], output[10];
    uint64_t result_bits = 0u;

    if (xb9_binary64_to_ext80(UINT64_C(0x3FF4000000000000), input) !=
        XB9_LONG_DOUBLE_CONVERT_OK)
        return 0;

    callback_calls = 0u;
    if (xb9_test_call_sysv_ext80_unary(input, output) != 0 ||
        callback_calls != 1u)
        return 0;
    if (xb9_ext80_to_binary64(output, &result_bits, NULL) !=
        XB9_LONG_DOUBLE_CONVERT_OK)
        return 0;
    return result_bits == UINT64_C(0x4006000000000000); /* 2.75 */
}

static int test_inexact_guest_argument(void) {
    uint8_t input[10], output[10];
    uint64_t result_bits = 0u;

    /* 1 + 2^-53 narrows to even binary64 1.0 before the Windows callback. */
    make_ext80(UINT64_C(0x8000000000000400), 0x3FFFu, input);
    callback_calls = 0u;
    if (xb9_test_call_sysv_ext80_unary(input, output) != 0 ||
        callback_calls != 1u)
        return 0;
    if (xb9_ext80_to_binary64(output, &result_bits, NULL) !=
        XB9_LONG_DOUBLE_CONVERT_OK)
        return 0;
    return result_bits == UINT64_C(0x4002000000000000); /* 2.25 */
}

static int test_invalid_guest_argument_fails_closed(void) {
    uint8_t input[10], output[10];
    unsigned calls_before;

    make_ext80(UINT64_C(0x0000000000000001), 0x3FFFu, input);
    memset(output, 0, sizeof(output));
    callback_calls = 0u;
    calls_before = callback_calls;
    if (xb9_test_call_sysv_ext80_unary(input, output) != 0)
        return 0;
    if (callback_calls != calls_before)
        return 0;

    /* Canonical positive x87 quiet NaN returned in ST(0). */
    return output[0] == 0x00u && output[1] == 0x00u &&
           output[2] == 0x00u && output[3] == 0x00u &&
           output[4] == 0x00u && output[5] == 0x00u &&
           output[6] == 0x00u && output[7] == 0xC0u &&
           output[8] == 0xFFu && output[9] == 0x7Fu;
}

static int test_registry_selects_real_thunk(void) {
    const uint64_t thunk_address =
        (uint64_t)(uintptr_t)&xb9_sysv_ext80_unary_double_thunk;
    const xb_macho_import_bridge_entry entry = {
        "_darwin_long_double_symbol",
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_EXT80_UNARY_TO_BINARY64_UNARY,
        XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
        XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
        0u
    };
    xb_macho_import_bridge_entry configured = entry;
    xb_macho_import_bridge_registry registry;
    uint64_t selected = 0u;
    xb_macho_import_bridge_signature signature =
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_INVALID;

    configured.bridge_address = thunk_address;
    registry.entries = &configured;
    registry.entry_count = 1u;

    if (xb_macho_validate_import_bridge_registry(&registry) !=
        XB_MACHO_IMPORT_BRIDGE_OK)
        return 0;
    if (xb_macho_select_import_bridge(
            &registry, entry.symbol_name, UINT64_C(0x40001000),
            &selected, &signature) != XB_MACHO_IMPORT_BRIDGE_OK)
        return 0;
    return selected == thunk_address &&
           signature ==
               XB_MACHO_IMPORT_BRIDGE_SIGNATURE_EXT80_UNARY_TO_BINARY64_UNARY;
}

int main(void) {
    if (!test_exact_guest_call()) return 1;
    if (!test_inexact_guest_argument()) return 2;
    if (!test_invalid_guest_argument_fails_closed()) return 3;
    if (!test_registry_selects_real_thunk()) return 4;

    puts("XB9_82_SYSV_EXT80_CALL_THUNK_OK");
    puts("XB9_82_REAL_IMPORT_BRIDGE_SELECTION_OK");
    return 0;
}

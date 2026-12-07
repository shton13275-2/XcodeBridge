#include "long_double_callback_bridge.h"

#include <stdio.h>
#include <string.h>

static volatile unsigned callback_calls = 0u;

static double XB9_WIN64_ABI test_windows_callback(double value) {
    ++callback_calls;
    return value * 2.0 + 0.25;
}

typedef xb9_long_double_convert_status (XB9_SYSV_ABI *xb9_sysv_bridge_entry)(
    const uint8_t input_ext80[10],
    xb9_long_double_win64_callback callback,
    uint8_t output_ext80[10],
    int *out_inexact);

static void make_ext80(uint64_t significand, uint16_t sign_exponent,
                       uint8_t out[10]) {
    unsigned i;
    for (i = 0u; i < 8u; ++i)
        out[i] = (uint8_t)(significand >> (i * 8u));
    out[8] = (uint8_t)sign_exponent;
    out[9] = (uint8_t)(sign_exponent >> 8u);
}

static int windows_double_uses_binary64(void) {
    const double one = 1.0;
    uint64_t bits = 0u;
    memcpy(&bits, &one, sizeof(bits));
    return bits == UINT64_C(0x3FF0000000000000);
}

int main(void) {
    xb9_sysv_bridge_entry bridge = xb9_bridge_ext80_unary_to_win64;
    uint8_t input[10], output[10], original_output[10];
    uint64_t result_bits = 0u;
    int inexact = -1;
    unsigned calls_before;

    if (!windows_double_uses_binary64()) return 1;

    /* Exact 1.25 -> Windows callback computes 2.75 -> ext80 output. */
    if (xb9_binary64_to_ext80(UINT64_C(0x3FF4000000000000), input) !=
        XB9_LONG_DOUBLE_CONVERT_OK)
        return 2;
    memset(output, 0, sizeof(output));
    if (bridge(input, test_windows_callback, output, &inexact) !=
        XB9_LONG_DOUBLE_CONVERT_OK || inexact != 0 || callback_calls != 1u)
        return 3;
    if (xb9_ext80_to_binary64(output, &result_bits, NULL) !=
        XB9_LONG_DOUBLE_CONVERT_OK ||
        result_bits != UINT64_C(0x4006000000000000))
        return 4;

    /* 1 + 2^-53 is halfway between binary64 values and rounds to even 1.0.
     * The adapter must carry the input's inexact indication through the call. */
    make_ext80(UINT64_C(0x8000000000000400), 0x3FFFu, input);
    if (bridge(input, test_windows_callback, output, &inexact) !=
        XB9_LONG_DOUBLE_CONVERT_OK || inexact != 1 || callback_calls != 2u)
        return 5;
    if (xb9_ext80_to_binary64(output, &result_bits, NULL) !=
        XB9_LONG_DOUBLE_CONVERT_OK ||
        result_bits != UINT64_C(0x4002000000000000))
        return 6;

    /* Invalid ext80 must not call the Windows callback or publish partial data. */
    make_ext80(UINT64_C(0x0000000000000001), 0x3FFFu, input);
    memset(output, 0xA5, sizeof(output));
    memcpy(original_output, output, sizeof(output));
    calls_before = callback_calls;
    inexact = -1;
    if (bridge(input, test_windows_callback, output, &inexact) !=
        XB9_LONG_DOUBLE_CONVERT_INVALID_EXT80_ENCODING ||
        inexact != 0 || callback_calls != calls_before ||
        memcmp(output, original_output, sizeof(output)) != 0)
        return 7;

    /* A null callback is rejected without changing the output buffer. */
    if (bridge(input, NULL, output, &inexact) !=
        XB9_LONG_DOUBLE_CONVERT_INVALID_ARGUMENT ||
        memcmp(output, original_output, sizeof(output)) != 0)
        return 8;

    /* Input/output aliasing is safe because the bridge stages its result. */
    if (xb9_binary64_to_ext80(UINT64_C(0x3FF4000000000000), input) !=
        XB9_LONG_DOUBLE_CONVERT_OK)
        return 9;
    if (bridge(input, test_windows_callback, input, &inexact) !=
        XB9_LONG_DOUBLE_CONVERT_OK)
        return 10;
    if (xb9_ext80_to_binary64(input, &result_bits, NULL) !=
        XB9_LONG_DOUBLE_CONVERT_OK ||
        result_bits != UINT64_C(0x4006000000000000))
        return 11;

    puts("XB9_80_LONG_DOUBLE_CALLBACK_BRIDGE_OK");
    return 0;
}

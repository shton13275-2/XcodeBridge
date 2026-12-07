#include "long_double_callback_bridge.h"

#include <string.h>

_Static_assert(sizeof(double) == sizeof(uint64_t),
               "the Windows callback contract requires binary64-sized double");

xb9_long_double_convert_status XB9_SYSV_ABI
xb9_bridge_ext80_unary_to_win64(
    const uint8_t input_ext80[10],
    xb9_long_double_win64_callback callback,
    uint8_t output_ext80[10],
    int *out_inexact) {
    uint64_t input_bits, result_bits;
    double callback_input, callback_result;
    uint8_t staged_output[10];
    int input_inexact = 0;
    xb9_long_double_convert_status status;

    if (out_inexact != NULL) *out_inexact = 0;
    if (input_ext80 == NULL || callback == NULL || output_ext80 == NULL)
        return XB9_LONG_DOUBLE_CONVERT_INVALID_ARGUMENT;

    status = xb9_ext80_to_binary64(input_ext80, &input_bits, &input_inexact);
    if (status != XB9_LONG_DOUBLE_CONVERT_OK) return status;

    memcpy(&callback_input, &input_bits, sizeof(callback_input));
    callback_result = callback(callback_input);
    memcpy(&result_bits, &callback_result, sizeof(result_bits));

    status = xb9_binary64_to_ext80(result_bits, staged_output);
    if (status != XB9_LONG_DOUBLE_CONVERT_OK) return status;

    /* Stage the complete result before publishing it. This also allows the
     * input and output ten-byte buffers to alias safely. */
    memcpy(output_ext80, staged_output, sizeof(staged_output));
    if (out_inexact != NULL) *out_inexact = input_inexact;
    return XB9_LONG_DOUBLE_CONVERT_OK;
}

#ifndef XB9_LONG_DOUBLE_CONVERT_H
#define XB9_LONG_DOUBLE_CONVERT_H

#include <stdint.h>

typedef enum xb9_long_double_convert_status {
    XB9_LONG_DOUBLE_CONVERT_OK = 0,
    XB9_LONG_DOUBLE_CONVERT_INVALID_ARGUMENT = 1,
    XB9_LONG_DOUBLE_CONVERT_INVALID_EXT80_ENCODING = 2
} xb9_long_double_convert_status;

/* ext80 is ten little-endian bytes: eight significand bytes followed by the
 * sign/exponent word. The converter does not use the host long double type. */
xb9_long_double_convert_status xb9_ext80_to_binary64(
    const uint8_t ext80[10], uint64_t *binary64_bits, int *out_inexact);

/* Converts an IEEE-754 binary64 bit pattern to ten-byte ext80. Every finite
 * binary64 value is exactly representable in x87 extended precision. */
xb9_long_double_convert_status xb9_binary64_to_ext80(
    uint64_t binary64_bits, uint8_t out_ext80[10]);

#endif

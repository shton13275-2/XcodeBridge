#ifndef XB9_LONG_DOUBLE_CALLBACK_BRIDGE_H
#define XB9_LONG_DOUBLE_CALLBACK_BRIDGE_H

#include "long_double_convert.h"

#if defined(__clang__) || defined(__GNUC__)
#define XB9_SYSV_ABI __attribute__((sysv_abi))
#define XB9_WIN64_ABI __attribute__((ms_abi))
#else
#error This bridge requires a compiler with explicit SysV and Microsoft x64 ABI attributes.
#endif

typedef double (XB9_WIN64_ABI *xb9_long_double_win64_callback)(double value);

/* Symbol-specific adapter for a Darwin ext80 unary callback whose Windows
 * implementation accepts and returns binary64. Both ext80 buffers use the
 * ten-byte little-endian representation defined by long_double_convert.h. */
xb9_long_double_convert_status XB9_SYSV_ABI
xb9_bridge_ext80_unary_to_win64(
    const uint8_t input_ext80[10],
    xb9_long_double_win64_callback callback,
    uint8_t output_ext80[10],
    int *out_inexact);

#endif

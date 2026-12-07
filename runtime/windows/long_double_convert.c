#include "long_double_convert.h"

#include <stddef.h>

#define XB9_EXT80_INTEGER_BIT UINT64_C(0x8000000000000000)
#define XB9_EXT80_FRACTION_MASK UINT64_C(0x7FFFFFFFFFFFFFFF)
#define XB9_BINARY64_FRACTION_MASK UINT64_C(0x000FFFFFFFFFFFFF)
#define XB9_BINARY64_EXPONENT_MASK UINT64_C(0x7FF0000000000000)
#define XB9_BINARY64_SIGN_MASK UINT64_C(0x8000000000000000)
#define XB9_BINARY64_INFINITY UINT64_C(0x7FF0000000000000)
#define XB9_EXT80_EXPONENT_MASK UINT16_C(0x7FFF)
#define XB9_EXT80_EXPONENT_BIAS 16383

static uint64_t xb9_read_u64_le(const uint8_t *bytes) {
    uint64_t value = 0u;
    unsigned i;
    for (i = 0u; i < 8u; ++i)
        value |= (uint64_t)bytes[i] << (i * 8u);
    return value;
}

static uint16_t xb9_read_u16_le(const uint8_t *bytes) {
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8u));
}

static void xb9_write_u64_le(uint8_t *bytes, uint64_t value) {
    unsigned i;
    for (i = 0u; i < 8u; ++i)
        bytes[i] = (uint8_t)(value >> (i * 8u));
}

static void xb9_write_u16_le(uint8_t *bytes, uint16_t value) {
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8u);
}

static unsigned xb9_msb_index_u64(uint64_t value) {
    unsigned index = 0u;
    while (value >>= 1u) ++index;
    return index;
}

/* Round value / 2^shift to nearest integer, ties to even. */
static uint64_t xb9_round_shift_right_u64(
    uint64_t value, unsigned shift, int *out_inexact) {
    uint64_t quotient, remainder, halfway;
    if (out_inexact != NULL) *out_inexact = 0;
    if (shift == 0u) return value;
    if (shift > 64u) {
        if (out_inexact != NULL && value != 0u) *out_inexact = 1;
        return 0u;
    }
    if (shift == 64u) {
        if (out_inexact != NULL && value != 0u) *out_inexact = 1;
        halfway = UINT64_C(0x8000000000000000);
        return value > halfway ? 1u : 0u;
    }
    quotient = value >> shift;
    remainder = value & ((UINT64_C(1) << shift) - 1u);
    if (out_inexact != NULL && remainder != 0u) *out_inexact = 1;
    halfway = UINT64_C(1) << (shift - 1u);
    if (remainder > halfway ||
        (remainder == halfway && (quotient & UINT64_C(1)) != 0u))
        ++quotient;
    return quotient;
}

xb9_long_double_convert_status xb9_ext80_to_binary64(
    const uint8_t ext80[10], uint64_t *binary64_bits, int *out_inexact) {
    uint64_t significand, fraction, payload, rounded;
    uint16_t sign_exponent, exponent;
    uint64_t sign;
    int scale, unbiased_exponent, local_inexact = 0;
    unsigned msb, shift;

    if (ext80 == NULL || binary64_bits == NULL)
        return XB9_LONG_DOUBLE_CONVERT_INVALID_ARGUMENT;
    if (out_inexact != NULL) *out_inexact = 0;

    significand = xb9_read_u64_le(ext80);
    sign_exponent = xb9_read_u16_le(ext80 + 8u);
    exponent = (uint16_t)(sign_exponent & XB9_EXT80_EXPONENT_MASK);
    sign = (uint64_t)(sign_exponent & UINT16_C(0x8000)) << 48u;

    if (exponent == XB9_EXT80_EXPONENT_MASK) {
        if ((significand & XB9_EXT80_INTEGER_BIT) == 0u)
            return XB9_LONG_DOUBLE_CONVERT_INVALID_EXT80_ENCODING;
        fraction = significand & XB9_EXT80_FRACTION_MASK;
        if (fraction == 0u) {
            *binary64_bits = sign | XB9_BINARY64_INFINITY;
            return XB9_LONG_DOUBLE_CONVERT_OK;
        }
        payload = fraction >> 11u;
        if (payload == 0u) payload = 1u;
        *binary64_bits = sign | XB9_BINARY64_INFINITY | payload;
        if (out_inexact != NULL &&
            (fraction & ((UINT64_C(1) << 11u) - 1u)) != 0u)
            *out_inexact = 1;
        return XB9_LONG_DOUBLE_CONVERT_OK;
    }

    if (significand == 0u) {
        *binary64_bits = sign;
        return XB9_LONG_DOUBLE_CONVERT_OK;
    }

    if (exponent != 0u &&
        (significand & XB9_EXT80_INTEGER_BIT) == 0u)
        return XB9_LONG_DOUBLE_CONVERT_INVALID_EXT80_ENCODING;

    /* Pseudo-denormals (exp=0, integer bit=1) have the same value as exp=1.
     * True ext80 subnormals use this base scale with a lower leading bit. */
    scale = (int)(exponent == 0u ? 1u : exponent) -
            XB9_EXT80_EXPONENT_BIAS - 63;
    msb = xb9_msb_index_u64(significand);
    unbiased_exponent = scale + (int)msb;

    if (unbiased_exponent > 1023) {
        *binary64_bits = sign | XB9_BINARY64_INFINITY;
        if (out_inexact != NULL) *out_inexact = 1;
        return XB9_LONG_DOUBLE_CONVERT_OK;
    }

    if (unbiased_exponent >= -1022) {
        if (msb > 52u) {
            shift = msb - 52u;
            rounded = xb9_round_shift_right_u64(
                significand, shift, &local_inexact);
        } else {
            rounded = significand << (52u - msb);
        }
        if (rounded == (UINT64_C(1) << 53u)) {
            rounded >>= 1u;
            ++unbiased_exponent;
        }
        if (out_inexact != NULL) *out_inexact = local_inexact;
        if (unbiased_exponent > 1023) {
            *binary64_bits = sign | XB9_BINARY64_INFINITY;
            if (out_inexact != NULL) *out_inexact = 1;
            return XB9_LONG_DOUBLE_CONVERT_OK;
        }
        *binary64_bits = sign |
            ((uint64_t)(unbiased_exponent + 1023) << 52u) |
            (rounded & XB9_BINARY64_FRACTION_MASK);
        return XB9_LONG_DOUBLE_CONVERT_OK;
    }

    /* Subnormal binary64 values are integral multiples of 2^-1074. */
    {
        int right_shift = -(scale + 1074);
        if (right_shift < 0) {
            unsigned left_shift = (unsigned)(-right_shift);
            if (left_shift >= 64u ||
                significand > (UINT64_MAX >> left_shift))
                return XB9_LONG_DOUBLE_CONVERT_INVALID_EXT80_ENCODING;
            rounded = significand << left_shift;
        } else {
            rounded = xb9_round_shift_right_u64(
                significand, (unsigned)right_shift, &local_inexact);
        }
    }
    if (out_inexact != NULL) *out_inexact = local_inexact;
    if (rounded >= (UINT64_C(1) << 52u)) {
        /* Rounding the largest subnormal can produce the smallest normal. */
        *binary64_bits = sign | (UINT64_C(1) << 52u);
    } else {
        *binary64_bits = sign | rounded;
    }
    return XB9_LONG_DOUBLE_CONVERT_OK;
}

xb9_long_double_convert_status xb9_binary64_to_ext80(
    uint64_t binary64_bits, uint8_t out_ext80[10]) {
    uint64_t sign, fraction, significand;
    unsigned exponent;
    int unbiased_exponent;
    uint16_t ext_exponent;

    if (out_ext80 == NULL)
        return XB9_LONG_DOUBLE_CONVERT_INVALID_ARGUMENT;

    sign = (binary64_bits & XB9_BINARY64_SIGN_MASK) != 0u
        ? UINT64_C(0x8000) : 0u;
    exponent = (unsigned)((binary64_bits & XB9_BINARY64_EXPONENT_MASK) >> 52u);
    fraction = binary64_bits & XB9_BINARY64_FRACTION_MASK;

    if (exponent == 0x7FFu) {
        ext_exponent = UINT16_C(0x7FFF);
        significand = XB9_EXT80_INTEGER_BIT | (fraction << 11u);
    } else if (exponent == 0u && fraction == 0u) {
        ext_exponent = 0u;
        significand = 0u;
    } else if (exponent == 0u) {
        unsigned msb = xb9_msb_index_u64(fraction);
        unbiased_exponent = -1074 + (int)msb;
        ext_exponent = (uint16_t)(unbiased_exponent + XB9_EXT80_EXPONENT_BIAS);
        significand = fraction << (63u - msb);
    } else {
        unbiased_exponent = (int)exponent - 1023;
        ext_exponent = (uint16_t)(unbiased_exponent + XB9_EXT80_EXPONENT_BIAS);
        significand = ((UINT64_C(1) << 52u) | fraction) << 11u;
    }

    xb9_write_u64_le(out_ext80, significand);
    xb9_write_u16_le(out_ext80 + 8u, (uint16_t)(sign | ext_exponent));
    return XB9_LONG_DOUBLE_CONVERT_OK;
}

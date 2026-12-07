#include "long_double_convert.h"

#include <stdio.h>
#include <string.h>

#define CHECK(expr, code) do { if (!(expr)) return (code); } while (0)

static void make_ext80(uint64_t significand, uint16_t sign_exponent,
                       uint8_t out[10]) {
    unsigned i;
    for (i = 0u; i < 8u; ++i)
        out[i] = (uint8_t)(significand >> (i * 8u));
    out[8] = (uint8_t)sign_exponent;
    out[9] = (uint8_t)(sign_exponent >> 8u);
}

static int expect_ext_to_double(uint64_t significand, uint16_t sign_exponent,
                                uint64_t expected, int expected_inexact) {
    uint8_t bytes[10];
    uint64_t actual = 0u;
    int inexact = -1;
    make_ext80(significand, sign_exponent, bytes);
    if (xb9_ext80_to_binary64(bytes, &actual, &inexact) !=
        XB9_LONG_DOUBLE_CONVERT_OK) return 0;
    return actual == expected && inexact == expected_inexact;
}

int main(void) {
    static const uint64_t patterns[] = {
        UINT64_C(0x0000000000000000), UINT64_C(0x8000000000000000),
        UINT64_C(0x3FF0000000000000), UINT64_C(0x3FF8000000000000),
        UINT64_C(0x0000000000000001), UINT64_C(0x000FFFFFFFFFFFFF),
        UINT64_C(0x0010000000000000), UINT64_C(0x7FEFFFFFFFFFFFFF),
        UINT64_C(0x7FF0000000000000), UINT64_C(0xFFF0000000000000),
        UINT64_C(0x7FF8000000001234), UINT64_C(0x7FF0000000001234),
        UINT64_C(0xBFD5555555555555), UINT64_C(0x400921FB54442D18)
    };
    uint8_t ext80[10], roundtrip[10];
    uint64_t actual;
    int inexact;
    size_t i;

    /* Exactly representable normal values. */
    CHECK(expect_ext_to_double(UINT64_C(0x8000000000000000), 0x3FFFu,
                               UINT64_C(0x3FF0000000000000), 0), 1);
    CHECK(expect_ext_to_double(UINT64_C(0xC000000000000000), 0x3FFFu,
                               UINT64_C(0x3FF8000000000000), 0), 2);

    /* Halfway cases verify round-to-nearest, ties-to-even for even and odd
     * retained significands. */
    CHECK(expect_ext_to_double(UINT64_C(0x8000000000000400), 0x3FFFu,
                               UINT64_C(0x3FF0000000000000), 1), 3);
    CHECK(expect_ext_to_double(UINT64_C(0x8000000000000C00), 0x3FFFu,
                               UINT64_C(0x3FF0000000000002), 1), 4);

    /* Binary64 subnormal boundary, underflow tie, and just-above-tie. */
    CHECK(expect_ext_to_double(UINT64_C(0x8000000000000000), 0x3BCDu,
                               UINT64_C(0x0000000000000001), 0), 5);
    CHECK(expect_ext_to_double(UINT64_C(0x8000000000000000), 0x3BCCu,
                               UINT64_C(0x0000000000000000), 1), 6);
    CHECK(expect_ext_to_double(UINT64_C(0x8000000000000001), 0x3BCCu,
                               UINT64_C(0x0000000000000001), 1), 7);

    /* Maximum finite binary64 and finite ext80 overflow. */
    CHECK(expect_ext_to_double(UINT64_C(0xFFFFFFFFFFFFF800), 0x43FEu,
                               UINT64_C(0x7FEFFFFFFFFFFFFF), 0), 8);
    CHECK(expect_ext_to_double(UINT64_C(0x8000000000000000), 0x43FFu,
                               UINT64_C(0x7FF0000000000000), 1), 9);

    /* ext80 true subnormal underflow, pseudo-denormal canonicalization,
     * and signed zero. */
    CHECK(expect_ext_to_double(UINT64_C(0x0000000000000001), 0x0000u,
                               UINT64_C(0x0000000000000000), 1), 10);
    CHECK(expect_ext_to_double(UINT64_C(0xC000000000000000), 0x0000u,
                               UINT64_C(0x0000000000000000), 1), 11);
    CHECK(expect_ext_to_double(UINT64_C(0x0000000000000000), 0x8000u,
                               UINT64_C(0x8000000000000000), 0), 12);

    /* Non-canonical unnormal and unsupported special encodings are rejected. */
    make_ext80(UINT64_C(0x0000000000000001), 0x3FFFu, ext80);
    CHECK(xb9_ext80_to_binary64(ext80, &actual, &inexact) ==
          XB9_LONG_DOUBLE_CONVERT_INVALID_EXT80_ENCODING, 13);
    make_ext80(UINT64_C(0x0000000000000000), 0x7FFFu, ext80);
    CHECK(xb9_ext80_to_binary64(ext80, &actual, &inexact) ==
          XB9_LONG_DOUBLE_CONVERT_INVALID_EXT80_ENCODING, 14);
    CHECK(xb9_ext80_to_binary64(NULL, &actual, &inexact) ==
          XB9_LONG_DOUBLE_CONVERT_INVALID_ARGUMENT, 15);
    CHECK(xb9_binary64_to_ext80(UINT64_C(0), NULL) ==
          XB9_LONG_DOUBLE_CONVERT_INVALID_ARGUMENT, 16);

    /* Every binary64 bit pattern in this representative set round-trips
     * exactly through the explicit ten-byte ext80 representation. */
    for (i = 0u; i < sizeof(patterns) / sizeof(patterns[0]); ++i) {
        CHECK(xb9_binary64_to_ext80(patterns[i], ext80) ==
              XB9_LONG_DOUBLE_CONVERT_OK, 20);
        CHECK(xb9_ext80_to_binary64(ext80, &actual, &inexact) ==
              XB9_LONG_DOUBLE_CONVERT_OK, 21);
        CHECK(actual == patterns[i], 22);
        CHECK(xb9_binary64_to_ext80(actual, roundtrip) ==
              XB9_LONG_DOUBLE_CONVERT_OK, 23);
        CHECK(memcmp(ext80, roundtrip, sizeof(ext80)) == 0, 24);
    }

    puts("XB9_79_LONG_DOUBLE_CONVERSION_OK");
    return 0;
}

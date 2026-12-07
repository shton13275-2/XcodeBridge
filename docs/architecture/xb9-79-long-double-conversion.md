# XB9-79: Convert Darwin ext80 long double to Windows binary64

## Goal

XB9-78 established that Darwin x86_64 long double uses an 80-bit x87
extended value in 16-byte storage, while Windows x64 long double is
binary64/double. This stage adds an explicit bit-level conversion helper
without depending on the host compiler's long double type.

## API

`xb9_ext80_to_binary64` consumes the ten-byte little-endian ext80 encoding
(64-bit explicit significand followed by the sign/exponent word) and returns
the IEEE-754 binary64 bit pattern. It reports whether finite conversion
required rounding, underflow, or overflow through an `out_inexact` flag.

`xb9_binary64_to_ext80` expands a binary64 bit pattern into ten-byte ext80.
Every finite binary64 value is exactly representable in x87 extended
precision; signed zero, infinities, and NaN sign/payload bits are mapped
explicitly.

Neither function uses `long double`, `double` arithmetic, the host FPU, or
the process floating-point rounding mode. Results are produced using integer
operations and round-to-nearest, ties-to-even.

## Numeric behavior

- Normal values are rounded to the 53-bit binary64 significand.
- Subnormal binary64 values are rounded in units of 2^-1074; ties go to even.
- Values beyond the finite binary64 range become signed infinity and set
  `out_inexact`.
- Underflow to zero and inexact subnormal results set `out_inexact`.
- Signed zero is preserved.
- Infinity and NaN sign/payload information is mapped explicitly. NaN payload
  bits below the binary64 payload precision may be discarded.
- Pseudo-denormal ext80 encodings (exponent zero with the explicit integer
  bit set) are interpreted using their equivalent exponent-one value.
- Unsupported non-canonical unnormal/special encodings are rejected rather
  than guessed.

The conversion is intentionally not described as bit-preserving for
arbitrary extended values: narrowing from ext80 to binary64 can lose
precision and range. Callers must decide how to handle the `inexact` result
and infinities/NaNs according to the bridged symbol's contract.

## Tests

The fixture covers exact values, positive and negative zero, positive and
negative infinity, quiet and signaling NaN payloads, halfway ties for even
and odd retained significands, the smallest binary64 subnormal, the
half-minimum-subnormal tie, a just-above-half case, maximum finite binary64,
finite ext80 overflow, ext80 subnormal underflow, pseudo-denormals, invalid
encodings, and representative binary64-to-ext80-to-binary64 round trips.

Local validation passed with Clang and GCC under `-Wall -Wextra -Werror`,
and with AddressSanitizer/UndefinedBehaviorSanitizer. A separate randomized
check compared 30,000 canonical ext80 inputs against exact rational values
rounded by the host Python binary64 conversion.

The Windows 2025 workflow compiles and executes the same test program and
uploads the executable, assembly listing, and success output.

## Explicit boundary

This is a numeric conversion primitive only. It is not wired into the
Objective-C call gate, the Mach-O import resolver, or real framework calls.
Each bridged symbol must opt into conversion explicitly; blindly converting
all 80-bit values can alter results. It does not implement variadic
long-double arguments, vector types, or aggregates containing ext80 values.
No authentic Xcode binary is loaded or executed.

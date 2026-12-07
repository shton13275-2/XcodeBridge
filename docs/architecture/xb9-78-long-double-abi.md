# XB9-78: Compare Darwin and Windows x86_64 long double ABI

## Goal

Continue the ABI boundary inventory with long double, a scalar whose name
does not imply a shared representation across Darwin and Windows x64.

## Observed target difference

The same SDK-free source is compiled for Apple Darwin x86_64 and Windows x64
using the Clang installed on the Windows runner. The source contains compile
time size assertions so the target data models cannot be silently confused.

| Property | Apple Darwin x86_64 | Windows x64 |
|---|---|---|
| sizeof(long double) | 16 bytes | 8 bytes |
| Value representation | 80-bit x87 extended precision in 16-byte storage | IEEE-754 binary64, same as double |
| Arithmetic code | x87 instructions such as fldt, fstpt, faddp | SSE scalar-double instructions such as movsd and addsd |
| Callback argument | Extended value staged on stack | Scalar value in Windows x64 XMM/stack argument slots |
| Return location | x87 ST0 | XMM0 |

The generated Apple callback helper stages the extended value with fstpt
and calls the function pointer using the Darwin long-double convention.
The Windows helper stages the scalar with movsd and uses the Microsoft x64
calling convention. The representations and return channels are different.

## Compatibility consequence

A plain function-pointer cast or a generic ms_abi/sysv_abi call attribute
does not convert the long-double representation. Even where a typed bridge
can transition the register convention, the payload still differs: the
Darwin 80-bit value must be converted to Windows binary64 before the host
call, and any returned value must be extended back into the Darwin
representation.

This conversion can lose precision and can change behavior for values whose
range exceeds binary64. A real adapter therefore needs an explicit policy
for rounding, overflow, underflow, infinities, NaNs, and signed zero. It
cannot claim bit-preserving long-double interoperability.

## Validation

The Windows 2025 workflow uses Clang to generate assembly for both targets.
The verifier checks the size assertions, x87 extended operations and callback
sequence in the Darwin assembly, and SSE scalar-double operations and
callback sequence in the Windows assembly. The outputs and a machine-readable
JSON report are uploaded as a CI artifact.

This is compiler-codegen evidence only. No Apple runtime, Apple SDK headers,
Apple libraries, or authentic Xcode binaries are loaded or executed.

## Explicit boundary

This stage does not implement conversion thunks. It establishes that
long-double imports and exports need symbol-specific marshalling and explicit
numeric semantics. It does not cover vector types, complex numbers,
aggregates containing long double, or long-double variadic arguments.

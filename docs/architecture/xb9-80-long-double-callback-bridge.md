# XB9-80: Bridge one Darwin ext80 callback to a Windows binary64 callback

## Goal

XB9-79 introduced a bit-level converter between Darwin's ten-byte ext80
representation and Windows binary64. This stage connects that converter to
an actual mixed-ABI callback call, using one explicit and limited signature:
`double callback(double)`.

## Adapter contract

`xb9_bridge_ext80_unary_to_win64` is a SysV-ABI entry point. It accepts an
input ext80 byte buffer, a callback pointer explicitly typed as Microsoft
x64 ABI, an output ext80 buffer, and an optional inexact flag.

The adapter performs these steps:

1. Decode and convert the input ext80 value to binary64 bits.
2. Copy those bits into a Windows `double` object and invoke the `ms_abi`
   callback using its exact fixed signature.
3. Copy the callback's binary64 return bits and expand them into ext80.
4. Publish the complete ten-byte output only after all conversions succeed.

The input's `inexact` indicator is propagated to the caller. The callback
result is a binary64 value and is therefore exactly representable in ext80.
The output is staged locally first, so input and output buffers may alias
without corrupting the value before conversion completes.

## Windows fixture

The Windows test calls the SysV adapter through a `sysv_abi` function pointer.
The adapter calls a Windows `ms_abi` callback. The fixture verifies:

- Exact 1.25 input, callback result 2.75, and exact ext80 output.
- An ext80 halfway value that narrows to binary64 1.0 under ties-to-even,
  sets `inexact`, and returns the expected callback value.
- Invalid ext80 input is rejected before the callback runs and leaves the
  output buffer unchanged.
- A null callback is rejected without publishing output.
- Input/output buffer aliasing is safe.

## Validation

Local Clang and GCC hosted on Linux both compiled and executed the same
mixed-ABI adapter fixture successfully. The Windows workflow builds the
converter, adapter and probe with Clang for x86_64-pc-windows-msvc, then
executes the binary on the Windows 2025 runner and uploads its assembly and
execution marker.

## Explicit boundary

This is one symbol-specific unary adapter. It is not a generic function
marshaller, and it is not yet registered with the Mach-O import resolver.
Each bridged function needs a declared argument/return schema and a numeric
conversion policy. Other signatures, variadic calls, aggregates containing
long double, and values whose precision/range is not representable in
binary64 need separate adapters or explicit rejection.

No authentic Xcode binary or Apple runtime is loaded or executed.

# XB5-5: Executed Swift ABI behavior probes

## Goal

Measure a small, repeatable set of Swift data layouts and function-call behaviors on Windows x64 and Darwin x86_64. The probes run the same Swift source on both platforms and emit JSON for comparison.

## Probe coverage

- Scalar size, stride, and alignment for Int64, UInt64, Float, Double, and Bool.
- Frozen record and nested-record size, stride, alignment, and stored-property offsets.
- Runtime calls with signed integer arguments, mixed Float/Double arguments, and a record value.
- A C bridge in both directions: Swift calls imported C functions, and C calls a Swift function exported with \`@_cdecl\`.
- Runtime assertions are checked before a JSON report is emitted.

## Build and execution

The Windows job compiles the C bridge with MSVC and links it with the Swift probe using the installed Swift 6.4.3 toolchain. The Darwin job builds the same C bridge for \`x86_64-apple-macosx13.0\`, links the same Swift source, and runs the x86_64 executable under Rosetta when needed. Both upload \`swift-abi-behavior.json\`.

The comparison job validates both reports, compares measured layout fields and runtime results, records compiler versions and architectures, and uploads \`xb5-swift-abi-behavior-comparison\`.

## Interpretation limits

- The probes cover only the listed fixed-width scalar types, two record types, and simple integer C bridge signatures.
- Matching measurements do not prove general Swift ABI compatibility or identical register allocation for all signatures.
- Compiler versions differ (Windows Swift 6.4.3 and the current Apple-hosted Swift toolchain), so compiler-version and platform effects are not isolated.
- This does not implement Apple ABI on Windows or demonstrate AppKit, Foundation binary compatibility, dyld, or Xcode execution.

## Validation

XB5-5 is complete only when both platform jobs execute the probe successfully, the comparison job validates the JSON artifacts, and Python tests pass.

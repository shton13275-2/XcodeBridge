# XB5-5: Executed Swift ABI behavior probes

## Goal

Measure a small, repeatable set of Swift data layouts and function-call behaviors on Windows x64 and Darwin x86_64. The probes run the same Swift source on both platforms and emit JSON for comparison.

## Probe coverage

- Scalar size, stride, and alignment for Int64, UInt64, Float, Double, and Bool.
- Frozen record and nested-record size, stride, alignment, and stored-property offsets.
- Runtime calls with signed integer arguments, mixed Float/Double arguments, and a record value.
- A C bridge in both directions: Swift calls imported C functions, and C calls a Swift function exported with `@_cdecl`.
- Runtime assertions are checked before a JSON report is emitted.

## Build and execution

The Windows job compiles the C bridge with MSVC and links it with the Swift probe using the installed Swift 6.4.3 toolchain. The Darwin job builds the same C bridge for `x86_64-apple-macosx13.0`, links the same Swift source, and runs the x86_64 executable under Rosetta when needed. Both upload `swift-abi-behavior.json`.

The comparison job validates both reports, compares measured layout fields and runtime results, records compiler versions and architectures, and uploads `xb5-swift-abi-behavior-comparison`.

## Interpretation limits

- The probes cover only the listed fixed-width scalar types, two record types, and simple integer C bridge signatures.
- Matching measurements do not prove general Swift ABI compatibility or identical register allocation for all signatures.
- Compiler versions differ (Windows Swift 6.4.3 and the current Apple-hosted Swift toolchain), so compiler-version and platform effects are not isolated.
- This does not implement Apple ABI on Windows or demonstrate AppKit, Foundation binary compatibility, dyld, or Xcode execution.

## Validation

XB5-5 is complete only when both platform jobs execute the probe successfully, the comparison job validates the JSON artifacts, and Python tests pass.


## Recorded result: PR #18

The following results were observed in the uploaded \`xb5-swift-abi-behavior-comparison\` artifact from successful workflow run \`47046833858\` (comparison job \`144049560663\`). The Python tests passed in run \`47046833846\`, and the Mach-O LLVM cross-check passed in run \`47046833860\`.

| Type | Windows x64 | Darwin x86_64 | Match |
|---|---:|---:|---|
| Int64 size / alignment / stride | 8 / 8 / 8 | 8 / 8 / 8 | Yes |
| UInt64 size / alignment / stride | 8 / 8 / 8 | 8 / 8 / 8 | Yes |
| Float size / alignment / stride | 4 / 4 / 4 | 4 / 4 / 4 | Yes |
| Double size / alignment / stride | 8 / 8 / 8 | 8 / 8 / 8 | Yes |
| Bool size / alignment / stride | 1 / 1 / 1 | 1 / 1 / 1 | Yes |
| XB5LayoutRecord size / alignment / stride | 24 / 8 / 24 | 24 / 8 / 24 | Yes |
| XB5NestedRecord size / alignment / stride | 32 / 8 / 32 | 32 / 8 / 32 | Yes |

The stored-property offsets also matched:

- \`XB5LayoutRecord\`: integer 0, flag 8, decimal 16.
- \`XB5NestedRecord\`: prefix 0, payload 8.

All recorded runtime results matched:

| Probe | Windows | Darwin |
|---|---:|---:|
| Signed integer call | -12 | -12 |
| Mixed Float/Double call | 3.25 | 3.25 |
| Record integer after transform | 41 | 41 |
| Record flag after transform | 0 | 0 |
| Record decimal after transform | 3.0 | 3.0 |
| C calls Swift | 42 | 42 |
| Swift calls C | 42 | 42 |

Both targets report x86_64 and 64-bit pointers. The Windows compiler was Swift 6.4.3 targeting \`x86_64-unknown-windows-msvc\`; the Apple-hosted compiler was Swift 6.3.3, with the probe built for the recorded Darwin x86_64 target. Compiler versions therefore differ.

**Result:** all included measurements and calls matched. This does not demonstrate identical register assignment for arbitrary signatures, general Swift ABI compatibility, Apple framework compatibility, or Xcode execution. The next experiment should inspect generated assembly for a deliberately bounded set of signatures and document the target-specific calling-convention evidence.

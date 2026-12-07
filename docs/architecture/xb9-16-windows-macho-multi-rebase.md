# XB9-16: Windows Mach-O multiple in-image pointer rebases

## Purpose

Extend XB9-15 from one synthetic pointer fixup to a bounded sequence of multiple pointer fixups. The goal is to test whether a loader can maintain rebase state across multiple operations, advance offsets by pointer width, and validate every target before allocating memory.

This stage is a specification and implementation plan until a Windows run passes. It does not claim that multi-rebase support has been implemented or validated.

## Public format references

Apple's public dyld implementation is the primary reference for opcode dispatch, pointer-size advancement, ULEB counts, and segment-bound checks:

- [Apple dyld MachOAnalyzer.cpp](https://github.com/apple-oss-distributions/dyld/blob/main/common/MachOAnalyzer.cpp)
- [Apple dyld ImageLoaderMachOCompressed.cpp](https://github.com/apple-oss-distributions/dyld/blob/main/src/ImageLoaderMachOCompressed.cpp)
- [Apple XNU mach-o/loader.h, pinned revision](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/EXTERNAL_HEADERS/mach-o/loader.h)

The public dyld source demonstrates that immediate-count and ULEB-count operations advance by pointer size for each fixup. The implementation must follow the exact semantics and must not infer compatibility from opcode-name overlap alone.

## Proposed fixture contract

The next implementation should retain the bounded x86_64 synthetic image with __TEXT, __DATA, and __LINKEDIT, and add at least three pointer fixups in writable __DATA. At least two fixups should be consecutive; another should be separated by a gap so that the parser must correctly update or reset its segment offset.

Positive validation must:
1. Parse the complete opcode stream with strict bounds.
2. Validate each fixup location against __DATA and each original target against the synthetic __TEXT range.
3. Reject duplicate fixup locations and unsupported opcodes.
4. Apply the image slide to every pointer.
5. Verify every relocated pointer equals the actual mapped base plus its expected target offset.
6. Execute only the fixed synthetic entry points and verify their expected return values.

Negative fixtures must cover an out-of-range fixup location, a truncated ULEB value, and a pointer target outside the permitted synthetic image range. Every malformed case must be rejected before executable memory allocation.

## Security and compatibility boundaries

The parser must cap the number of fixups, use overflow-safe arithmetic, validate the entire stream before allocation, and never create RWX pages. Segment protections remain separate: __TEXT read/execute, __DATA read/write, and __LINKEDIT read-only.

No arbitrary Mach-O file is executed. The fixture contains no imports, dylibs, chained fixups, Objective-C/Swift metadata, or Apple frameworks. No Apple SDK, Xcode package, Apple framework binary, private header, or third-party source is downloaded or copied.

## Completion criteria

XB9-16 is complete only after:
- The synthetic fixture generator and focused Python tests pass.
- MSVC compiles the Windows probe with warnings treated as errors.
- Windows CI executes the valid fixture and all malformed fixtures with the expected results.
- The evidence artifact is inspected and the exact tested commit SHA is recorded.

A successful synthetic test will still not establish general dyld compatibility, Darwin startup/runtime support, Apple framework compatibility, or Xcode IDE launch on Windows.

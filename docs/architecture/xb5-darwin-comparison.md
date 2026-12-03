# XB5-3: Windows and Darwin Swift baseline comparison

## Goal

Collect comparable observations from the same Swift 6.4.3 release on Windows and macOS. The workflow compiles the same Foundation probe on both hosts and records each compiler's target metadata and the executable's native dependency format.

## Workflow

The \`darwin-swift-comparison\` job depends on the Windows \`swift-foundation\` job. It downloads that job's artifact from the same workflow run, installs Swift 6.4.3 on a macOS Intel runner, compiles and runs \`tests/xb4/swift_foundation_probe.swift\`, and captures \`otool -L\` output for the resulting Mach-O executable.

\`scripts/compare_swift_platforms.py\` combines the Windows JSON inventory with Darwin target metadata and Mach-O load dependencies. It reports compiler release and architecture matches, target triples, runtime library paths, PE imports, Mach-O dependencies, Swift runtime imports, and Darwin framework paths.

## Interpretation boundaries

- Matching Swift release numbers control one important variable; they do not make platform ABIs identical.
- Matching CPU architecture does not make PE/COFF and Mach-O binaries interchangeable.
- Windows DLL imports and Darwin Mach-O load commands are recorded separately, not normalized into a claim of binary compatibility.
- Framework paths are observed from the probe executable; their presence does not prove that all Apple framework APIs are available on Windows.
- This probe covers a small Foundation API surface only. It does not test AppKit, CoreGraphics compatibility, Objective-C runtime equivalence, dyld, or Xcode.

The report always sets \`abi_compatibility_established\` to \`false\`.

## Validation

Python unit tests cover Mach-O dependency extraction, version and architecture comparison, platform format reporting, missing target metadata, and the explicit non-claim.

The GitHub Actions artifact is the authoritative execution evidence. Until the Darwin job completes successfully, this stage is implementation-only and its runtime result is pending CI.

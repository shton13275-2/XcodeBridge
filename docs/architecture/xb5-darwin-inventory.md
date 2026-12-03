# XB5-3: Darwin Swift runtime evidence capture

## Purpose

Capture a Darwin-side baseline using Apple's hosted macOS toolchain and the same Swift Foundation probe already used by the Windows job. The job targets `x86_64-apple-macosx13.0` so the target architecture matches the existing Windows x64 inventory.

This is an evidence-collection step, not a compatibility verdict.

## Captured evidence

The `xb5-darwin-swift-inventory` artifact contains:

- Xcode version and the installed Swift compiler version
- macOS SDK path and requested target triple
- `swiftc -print-target-info` output
- the linked dependencies reported by `otool -L`
- global symbols reported by `nm -gU`
- compiler-reported runtime library paths, their existence, and dylib filenames found directly in those paths
- the compiled executable produced from the same `tests/xb4/swift_foundation_probe.swift` source used by the Windows inventory

The cross-target executable is inspected but not run. This avoids treating the macOS runner's host architecture or translation support as part of the test result.

## Interpretation boundaries

Swift's ABI documentation states that ABI is platform-specific. It also distinguishes the Swift calling convention from the platform's standard C calling convention. The document identifies Apple's x86-64 macOS standard ABI as based on System V, while the Windows x64 platform ABI follows Microsoft's x64 calling convention.

These facts make the platform boundary explicit, but they do not establish that every Swift-level convention differs, nor do they specify the exact ABI of every compiler release. The Swift ABI manifesto is a design and explanatory document and may contain historical material; captured compiler output and generated binaries remain necessary evidence.

The Windows inventory currently uses Swift 6.4.3. The Darwin job records the Swift version supplied by the hosted Xcode image rather than assuming it matches. A meaningful direct comparison must record and account for:

1. Swift compiler version
2. target architecture
3. deployment target / target triple
4. object format (PE/COFF versus Mach-O)
5. exported and imported symbol names
6. runtime library identities and dependencies

The Darwin job's target triple is fixed to x86-64 macOS for architecture alignment. If the hosted toolchain cannot compile that target, the job should fail visibly rather than silently switching to a different architecture.

## What this does not prove

- It does not prove Windows Swift binaries can load Darwin libraries or vice versa.
- It does not establish Apple ABI compatibility on Windows.
- It does not provide AppKit, CoreGraphics, dyld, or Xcode compatibility.
- A matching symbol name does not establish matching calling convention, type layout, ownership rules, or runtime behavior.
- The macOS hosted runner is an evidence source, not a Windows runtime dependency.

## Validation

The GitHub Actions job must compile the shared Foundation probe for the requested Darwin target and upload the metadata, dependency list, symbol list, and runtime-path inventory. The result is considered validated only when that job succeeds and its artifact is available for inspection.

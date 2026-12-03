# XB5-1: Swift runtime inventory

## Purpose

Capture reproducible facts about the installed native Windows Swift toolchain before investigating runtime/API compatibility. The inventory is based on the exact compiler's `-print-target-info`, PE import dependencies from `dumpbin /dependents`, and the runtime DLLs present in compiler-reported runtime directories.

## Generated evidence

The Windows Swift CI job writes `build/xb5/swift/swift-target-info.json`, `swift-compiler-version.txt`, `swift-pe-dependencies.txt`, `swift-runtime-dlls.json`, and the derived `swift-runtime-inventory.json`. These are uploaded as the `xb5-swift-runtime-inventory` artifact.

The report records:
- Swift compiler version and target triple
- compiler-reported runtime library and import paths, including whether each path exists
- runtime resource path and existence
- DLL names listed by `dumpbin /dependents`
- DLL names found in the existing runtime library directories

The report tool is `scripts/inspect_swift_runtime.py`; unit tests are in `tests/test_inspect_swift_runtime.py`.

## Interpretation

This is an inventory, not a compatibility verdict. It identifies the Swift toolchain's Windows target and observed runtime dependencies. It does not prove that the Windows Swift runtime matches Apple's Darwin Swift runtime, that Apple frameworks are present, or that Apple-built binaries can load.

## Validation

- Python unit tests validate target metadata, path existence reporting, dependency extraction, malformed input handling, and JSON output.
- The Windows workflow produces the evidence from the installed Swift 6.4.3 toolchain and uploads it even when a later probe step fails.
- Runtime paths are reported from the compiler's own target-info output; no hard-coded Swift installation paths are treated as evidence.

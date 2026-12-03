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

The report tool is `scripts/inspect_swift_runtime.py`; unit tests are in `tests/test_inspect_swift_runtime.py`. The parser reads the actual `runtimeLibraryImportPaths` key emitted by Swift 6.4.3 and retains support for the earlier `runtimeImportPaths` spelling.

## Observed Windows CI result

On the recorded PR head, Swift 6.4.3 reported target triple `x86_64-unknown-windows-msvc`. The Swift Foundation probe compiled and ran successfully on the Windows x64 runner. The captured executable imports `Foundation.dll`, `FoundationEssentials.dll`, `swiftCore.dll`, and `swiftSwiftOnoneSupport.dll`, alongside Windows system/runtime DLLs.

The compiler-reported import paths were:
- `.../usr/lib/swift/windows`
- `.../usr/lib/swift/windows/x86_64`

The inventory must preserve their existence status rather than infer compatibility from their names. In the captured target-info data, these import-path directories were reported but were not found by the inventory job's existence check. This is an observation about that CI runner and toolchain installation, not proof that the runtime is unusable; it requires follow-up investigation.

## Interpretation

This is an inventory, not a compatibility verdict. It identifies the Swift toolchain's Windows target and observed runtime dependencies. It does not prove that the Windows Swift runtime matches Apple's Darwin Swift runtime, that Apple frameworks are present, or that Apple-built binaries can load.

## Validation

- Python unit tests validate target metadata, both import-path key spellings, path existence reporting, dependency extraction, malformed input handling, and JSON output.
- The Windows workflow installed Swift 6.4.3, inspected compiler target configuration, compiled and ran the Swift Foundation probe, and uploaded the evidence artifact successfully.
- Runtime paths are reported from the compiler's own target-info output; no hard-coded Swift installation paths are treated as evidence.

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
- for each PE import, whether a matching DLL file was found in the compiler-reported runtime library directories, including its exact candidate path

The report tool is `scripts/inspect_swift_runtime.py`; unit tests are in `tests/test_inspect_swift_runtime.py`. The parser reads the actual `runtimeLibraryImportPaths` key emitted by Swift 6.4.3 and retains support for the earlier `runtimeImportPaths` spelling.

## Observed Windows CI result

On PR head `bd0cb17`, Swift 6.4.3 reported target triple `x86_64-unknown-windows-msvc`. The Swift Foundation probe compiled and ran successfully on the Windows x64 runner.

The captured executable's PE imports included:
- Swift toolchain DLLs: `Foundation.dll`, `FoundationEssentials.dll`, `swiftCore.dll`, and `swiftSwiftOnoneSupport.dll`
- Windows platform/runtime imports: `KERNEL32.dll`, `VCRUNTIME140.dll`, and several `api-ms-win-crt-*.dll` API-set names

The compiler-reported `runtimeLibraryPaths` included existing `usr/bin` directories and a non-existing `usr/lib/swift/windows` directory. The compiler-reported `runtimeLibraryImportPaths` pointed to `usr/lib/swift/windows` and its `x86_64` subdirectory; neither existed in the captured runner installation. The Swift DLL inventory nevertheless contained the imported Swift runtime/Foundation DLLs in the existing runtime library directories. This is why the report now resolves PE import names against the actual contents of the existing runtime library paths instead of assuming that the import-path list is authoritative.

The resolver deliberately labels Windows API-set imports separately and does not claim to locate them. A dependency absent from Swift's runtime directories is reported as not found in those directories only; it is not automatically classified as missing from Windows.

## Interpretation

This is a Windows toolchain dependency inventory, not a compatibility verdict. It establishes the target triple, captured PE imports, and whether matching DLLs are present in the compiler-reported Windows runtime library paths. It does not prove that the Windows Swift runtime matches Apple's Darwin Swift runtime, that Apple frameworks are present, or that Apple-built binaries can load.

## Validation

- Python unit tests cover target metadata, both import-path key spellings, path existence, PE dependency parsing, case-insensitive DLL resolution, Windows API-set classification, malformed input handling, and JSON output.
- On PR head `bd0cb17`, Swift 6.4.3 installed successfully, target configuration was inspected, the Swift Foundation probe compiled and ran, and its evidence artifact uploaded successfully.
- The follow-up dependency resolver is validated by Python tests and the same Windows CI artifact workflow.

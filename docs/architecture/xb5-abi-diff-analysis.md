# XB5-4: Windows and Darwin Swift ABI evidence comparison

## Purpose

Compare paired CI artifacts from the Windows Swift 6.4.3 toolchain and Apple's hosted Darwin toolchain. The comparison is descriptive: it records target metadata, object formats, dependency names, and exports from a small public Swift ABI probe. It does not issue an ABI-compatibility verdict.

## Probe surface

\`tests/xb5/swift_abi_probe.swift\` exports a public \`@frozen\` record containing \`Int64\` and \`Bool\`, a public Swift function, and a C-named export using \`@_cdecl\`. Windows builds a DLL and records \`dumpbin /exports\` and \`/headers\`; Darwin builds a dylib and records \`nm -gU\` and \`otool -hv\`.

## Comparison output

\`scripts/compare_swift_abi_inventories.py\` consumes the two uploaded artifact directories and writes \`swift-abi-comparison.json\`. It records compiler versions, target triples, architecture, platform, pointer width, macOS deployment target, object formats, dependencies, exported symbols, and presence of the C-named probe export on each platform. Exact symbol-name intersections are reported but not treated as ABI equivalence.

## Initial captured baseline

The XB5-3 artifact inspection recorded Windows Swift 6.4.3 targeting \`x86_64-unknown-windows-msvc\` and Darwin Swift 6.3.3 targeting \`x86_64-apple-macosx13.0\`. Both target architectures are x86_64 and 64-bit, but compiler versions and platforms differ. The Windows Foundation probe is PE32+; the Darwin Foundation probe is Mach-O 64-bit x86_64. Their Foundation dependency sets differ: Windows imports Foundation/Swift DLLs and Windows system/API-set DLLs, while Darwin links Foundation.framework and Swift system dylibs.

The initial Foundation executable's Darwin global-symbol inventory contained only the executable header and \`_main\`. That limited symbol surface motivated the dedicated public ABI probe in XB5-4.

## Interpretation limits

- Compiler versions differ, so this is not a controlled compiler-version comparison.
- Operating systems and object formats differ by design.
- A matching \`@_cdecl\` export name checks only that a named export is present; it does not validate register usage, stack layout, structure layout, ownership, error conventions, or runtime behavior.
- Swift-mangled symbol equality or inequality alone is not a compatibility verdict.
- This does not implement Apple ABI on Windows, load Darwin libraries on Windows, or establish AppKit, CoreFoundation, dyld, or Xcode compatibility.

## Validation

The Windows and Darwin jobs must each compile their ABI probe and produce export/header evidence. The comparison job downloads both artifacts and generates the JSON report. Python unit tests cover parsing, target comparison, C-named export detection, and malformed/missing inputs. All CI checks must pass before this stage is considered validated.

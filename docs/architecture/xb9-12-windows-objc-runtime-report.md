# XB9-12: Windows GNUstep Objective-C runtime identity and capability report

## Purpose

Record what the pinned Windows GNUstep toolchain actually compiles and executes, rather than extrapolating from the Linux GNUstep job or public source declarations. This stage is a bounded candidate-runtime observation for XcodeBridge's Apple-binary compatibility research.

It does not compare against a live Apple runtime and does not claim Apple ABI compatibility.

## Exact tested environment

The preceding Windows CI job log was inspected before this probe was added. It records:

- GitHub-hosted Windows runner, x64.
- Visual Studio LLVM/Clang 20.1.8.
- Clang target triple: `x86_64-pc-windows-msvc`.
- GNUstep Windows MSVC toolchain release tag: `release-20250219`.
- Objective-C compiler runtime selection: `-fobjc-runtime=gnustep-2.0`.
- ARC and blocks enabled in the existing probe compile flags.
- `GNUSTEP_RUNTIME=1` and `_NONFRAGILE_ABI=1`.
- Existing Windows Foundation, Objective-C runtime and CoreBase probes executed and emitted `FOUNDATION_PROBE_OK`, `OBJC_RUNTIME_PROBE_OK`, and `COREFOUNDATION_PROBE_OK`.

The release log reports `target_commitish=master`, which is not an immutable source commit. The release tag and binary asset are therefore recorded as the tested package identity; no source SHA is inferred from that field.

## New probe coverage

The XB9-12 Windows job adds:

1. Compiler version, target triple, selected Objective-C ABI, and relevant compile flags.
2. Runtime DLL names, file/product versions, SHA-256 hashes, and exported symbols for DLLs whose names contain `objc`.
3. Public symbols in the toolchain's `objc.lib` import library.
4. Runtime capability queries using `objc_test_capability()` for ARC, associated references, non-fragile ivars, exceptions, properties, and optional protocol support. A false result is recorded as unsupported; it is not silently treated as a build failure.
5. The compiled `BOOL` size, encoding, and signedness under the exact Windows toolchain header configuration.
6. Compiler-generated assembly for one ordinary Objective-C message send and one superclass message send.

The runtime report records observations only. It does not treat a capability result as proof of Apple-equivalent semantics. The assembly file is retained for review; symbol spelling or a successful compile alone is not an ABI-equivalence test.

## Why this test matters

XB9-11 identified the runtime ABI and message-dispatch boundary as a major obstacle. XB9-12 measures the actual Windows candidate selected by the existing CI rather than relying only on a source-level inventory.

This directly answers:

- Which compiler target and Objective-C runtime ABI are being used on Windows?
- Which optional libobjc2 capabilities does the installed runtime report?
- What `BOOL` representation does this exact toolchain expose?
- What code does this Clang build emit for normal and superclass sends?
- Which Objective-C runtime DLL and import-library symbols are present?

These facts narrow the compatibility gap. They do not show that an Apple-built Mach-O image can call those entry points safely.

## Linker failure diagnosis and correction

The first CI attempt compiled the report source but failed while linking it. `lld-link` reported unresolved relocations against libobjc2 Objective-C section-boundary symbols such as `__start_.objcrt$SEL`, `__stop.objcrt$CLS`, and related metadata sections. The pre-existing Foundation and Objective-C runtime probes in the same job had already linked and executed successfully.

The report translation unit originally contained no Objective-C class, selector, or method metadata of its own. The compiler-generated Objective-C initialization routine referenced the runtime metadata section boundaries, while that translation unit did not contribute the corresponding metadata sections. The corrected probe adds a small Foundation subclass and actually dispatches one method before collecting the report. This deliberately exercises the same normal Objective-C metadata-registration path as the already-passing runtime probe and ensures the report translation unit contributes metadata sections.

This correction is a targeted response to the observed linker diagnostics. It is not marked fixed until the subsequent Windows CI run links, executes, emits the success marker, and uploads the evidence.

## Apple compatibility boundary

No Apple SDK, Xcode package, Apple framework binary, private Apple component, or Apple runtime is downloaded, installed, or executed.

A live Apple-vs-Windows comparison is not part of this stage. The Windows GNUstep result must not be described as an Apple runtime result. In particular, the following remain unproven:

- Matching Apple compiler code generation and Objective-C ABI.
- Matching Apple runtime metadata representation and object layout.
- Matching ARC/weak-reference lifetime and synchronization semantics.
- Matching associated-object and Blocks behavior.
- Loading Apple-built Mach-O images against this Windows runtime.
- AppKit/Foundation system-service compatibility and Xcode launch.

## Validation

The Windows job passed in GitHub Actions run [#47606791741](https://github.com/actions/runs/47606791741), job ID `145947134481`, on head `c349864d5c541912a83bdd508a656b151dd697ee`.

Verified output:
- Clang 20.1.8; target `x86_64-pc-windows-msvc`; runtime selection `gnustep-2.0`.
- The metadata-anchor class registered and dispatched successfully, returning `42`.
- `BOOL.size=4`, `BOOL.encoding=i`, `BOOL.signed=1`; `STRICT_APPLE_COMPATIBILITY=0`.
- Runtime capability queries returned `1` for ARC, associated references, non-fragile ivars, exceptions, properties, and optional protocols.
- The report emitted `XB9_12_WINDOWS_OBJC_RUNTIME_REPORT_OK` and the workflow completed the assembly-only output step successfully.
- Evidence artifact: [xb4-gnustep-windows-probes](https://github.com/actions/runs/47606791741/artifacts/15968923116), artifact ID `15968923116`.

This is a verified pass for the pinned GNUstep Windows candidate only. In particular, the observed default Windows `BOOL` representation remains different from Apple's macOS `signed char` path identified in XB9-11. All six capability results indicate only that this installed libobjc2 runtime reports those capabilities; they do not prove Apple's semantics or ABI.

## Next decision

Use the actual capability, symbol, BOOL, and assembly output to choose one narrowly scoped follow-up:

- If the candidate lacks a required public runtime capability or symbol, document the concrete gap.
- If the symbol exists but code generation/calling convention is unverified, keep it classified as an ABI blocker.
- Do not add a compatibility shim until the expected Apple-side calling convention is supported by authoritative public evidence.

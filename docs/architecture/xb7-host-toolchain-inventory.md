# XB7-7: Host toolchain and SDK boundary inventory

## Purpose

XB7-6 established that the tested pinned Darling package archive contains command shims but did not provide the selected Swift or Clang compiler targets in the tested installation. XB7-7 therefore begins with a separate, read-only inventory of tools and SDK directory candidates already present on the CI host.

This stage does not install or download compilers, SDKs, Xcode, or Apple developer tools. It does not change the Darling package closure.

## Inventory implementation

`scripts/inventory_host_toolchains.py` records:

- Host operating system, release, architecture, and Python version.
- PATH-resolved locations for Clang, GCC, Swift, and linker command candidates.
- Bounded version-command output for discovered tools, including exit status and timeout state.
- A small set of SDK-related environment variables and platform-specific SDK directory candidates, including whether each candidate exists.

The script does not recursively crawl the host filesystem. It does not record the complete process environment, credentials, or unrelated environment variables. The report is uploaded separately for the Windows 2025 and Ubuntu 24.04 runners.

## Interpretation

Command discovery and version output are preliminary evidence only. They do not prove that a compiler can target Darwin, emit a valid Mach-O object, link against an Apple SDK, or run the result. A directory named like an SDK is not proof that its headers, libraries, frameworks, licensing terms, or ABI are suitable.

The Windows runner inventory describes tools preinstalled on that GitHub-hosted runner. It must not be confused with the user's local Windows PC configuration. The Ubuntu runner is a separate comparison environment. Neither host inventory demonstrates execution inside Darling.

## Next bounded experiment

After reviewing the two host inventory artifacts:

1. Select a compiler only if its exact executable and version are confirmed.
2. Check whether a permitted Darwin target triple is supported without fetching an Apple SDK.
3. If the compiler can emit a minimal Darwin object using only compiler built-ins, inspect its file type and architecture.
4. Treat linking as a separate stage; do not claim a usable Apple application build without a verified SDK and required framework libraries.
5. Preserve the existing prebuilt Mach-O-through-Darling test as an independent runtime test.

No Apple developer tools or SDKs are downloaded automatically. Any later SDK-dependent test requires an explicit source, licensing, and provenance review.

## Evidence boundary

XB7-7 initial inventory is complete only when the Windows and Ubuntu jobs upload reports and the focused unit tests pass. The stage is an inventory, not a compiler compatibility milestone. It does not establish Xcode.app, Xcode GUI, AppKit, SwiftUI, simulator, code-signing, or full Xcode build support.


## Initial CI inventory result — run #47258943230 (2026-12-04)

Run: https://github.com/actions/runs/47258943230

All three jobs completed successfully: Windows host inventory, Ubuntu host inventory, and the full Python unit-test suite. Both host JSON artifacts were uploaded:

- `xb7-host-toolchain-windows`
- `xb7-host-toolchain-ubuntu`

The observed Windows 2025 runner inventory reported:

- LLVM Clang, Clang++, and Clang-CL version 20.1.8, reporting target `x86_64-pc-windows-msvc`.
- MinGW GCC 15.2.0 and GNU linker 2.46.0.20260210.
- LLVM linker tools `ld.lld` and `lld` were discoverable.
- `swift` and `swiftc` were not found on PATH.
- The standard Windows Kits 10 Include and Lib directories and the Visual Studio installation root exist.
- The allowlisted SDK environment variables were not set in this job. The inventory did not enumerate individual Windows SDK version subdirectories.

The observed Ubuntu 24.04 runner inventory reported:

- Ubuntu Clang 18.1.3, target `x86_64-pc-linux-gnu`.
- GCC 13.3.0 and GNU ld 2.42.
- Swift and swiftc 6.4.3, target `x86_64-unknown-linux-gnu`.
- No Apple-specific SDK environment variable or Apple SDK path was identified by this bounded inventory.

The focused host-inventory tests and full Python suite passed: 105 tests total in the final run. The Windows and Ubuntu inventory jobs both completed and uploaded their reports.

### Interpretation and next test

These results establish that the tested Windows runner has a preinstalled Clang/LLVM toolchain and Windows SDK directory roots, while the Ubuntu runner has a Linux-targeted Clang/GCC/Swift toolchain. They do not establish that either Clang installation can emit Darwin Mach-O objects. The reported target triples are the defaults reported by each compiler, not a complete list of supported targets.

The next bounded experiment is to ask each host Clang to compile a tiny source file with an explicit x86_64 Apple Darwin target triple and no Apple SDK headers. If object generation succeeds, inspect the output's file type and architecture. Do not link an application or infer SDK/framework support from an object-file result. Keep the experiment independent of Darling's own missing compiler targets.


## XB7-7 next probe: compile-only Darwin object generation

`scripts/probe_host_darwin_object.py` invokes the discovered host `clang` with target `x86_64-apple-macosx13.0` to compile a tiny C source file to an object file. It uses no Apple SDK, headers, frameworks, linker, or runtime. The report verifies the 64-bit little-endian Mach-O magic and x86_64 CPU type.

The result is one of the explicit observation statuses: `compiler_not_found`, `compiler_launch_failed`, `compile_timed_out`, `compile_failed`, `object_missing`, `output_not_expected_macho`, or `darwin_macho_object_generated`. A completed observation is not itself a compatibility pass. Only the final status plus the verified object header establishes this narrow compile-only capability.

The Windows and Ubuntu jobs use the preinstalled host Clang discovered in the preceding inventory. They do not run the compiler inside Darling. They do not link an executable or attempt to run a Darwin binary. No Apple SDK or developer package is downloaded.


## Darwin object generation result — CI run #47259502427 (2026-12-04)

Run: https://github.com/actions/runs/47259502427

All five jobs completed successfully: Windows Darwin object probe, Ubuntu Darwin object probe, Windows host inventory, Ubuntu host inventory, and the full Python unit-test suite. Both Darwin object observation artifacts were uploaded.

Both compilers produced the same verified result for target `x86_64-apple-macosx13.0`:

- Windows 2025: `C:\\Program Files\\LLVM\\bin\\clang.EXE`, exit code 0.
- Ubuntu 24.04: `/usr/bin/clang`, exit code 0.
- Both reports recorded status `darwin_macho_object_generated`.
- Both output objects had 64-bit little-endian Mach-O magic and CPU type `16777223` (`CPU_TYPE_X86_64`).
- Both compiler stderr outputs were empty.

### Conclusion

The tested preinstalled Windows and Ubuntu host Clang compilers can each emit a minimal x86_64 Darwin Mach-O object without an Apple SDK. This is a verified host-side compile-only capability.

This result does not demonstrate application linking, availability of Apple SDK headers or libraries, framework resolution, code signing, simulator tooling, execution of the produced object, execution inside Darling, or Xcode compatibility. No Apple SDK was used. The result must not be described as a working macOS app build.

### Next bounded step

Investigate link-time requirements separately. First inventory whether any SDK-like headers and libraries already exist in the tested environment and identify the exact linker behavior without installing or downloading Apple tools. If no suitable Apple SDK is available, record application linking as blocked rather than substituting Windows/Linux SDKs or inferring support from the object file.

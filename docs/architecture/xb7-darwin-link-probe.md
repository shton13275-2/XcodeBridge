# XB7-8: Host Darwin linker boundary probe

## Purpose

XB7-7 proved that the tested Windows 2025 and Ubuntu 24.04 host Clang compilers can emit a minimal x86_64 Darwin Mach-O object. Object generation does not establish that a Darwin linker is available. XB7-8 separately observes the linker selected by Clang and attempts one minimal link operation.

This stage does not download or install Apple developer tools, an Apple SDK, or third-party toolchains. It does not change the Darling package closure.

## Read-only tool inventory

The host inventory now checks the following linker command names in addition to the previously recorded compilers and linkers:

- `ld64`
- `ld64.lld`
- `ld64.exe`
- `ld64.lld.exe`

A discovered command and its version output are preliminary evidence only. A command may be a wrapper, may not support the Darwin platform, or may not be selected by Clang. The Darwin link probe also captures Clang's `-###` dry-run output to record the planned driver invocation without running the linker.

## Bounded link experiment

`scripts/probe_host_darwin_link.py` asks the discovered host Clang to build a minimal x86_64 Darwin dynamic library for `x86_64-apple-macosx13.0`.

The attempt uses:

- `-fuse-ld=lld` to request the LLVM linker family explicitly.
- `-nostdlib` to avoid system startup objects and system libraries.
- Darwin `-dylib` and `-install_name` linker options.
- No Apple SDK headers, libraries, or frameworks.

The probe validates the output as a 64-bit little-endian Mach-O file with CPU type `16777223` (`CPU_TYPE_X86_64`) and file type `6` (`MH_DYLIB`). The structured status distinguishes missing compiler, driver dry-run errors, timeouts, launch errors, linker failures, missing output, invalid output, and a verified minimal dylib.

## Interpretation limits

Even if this minimal link succeeds, it does not prove that an executable or application can be linked, that Apple SDK headers or system libraries exist, that frameworks can be resolved, or that the result can be signed, loaded, or executed. It does not demonstrate Xcode, simulator, SwiftUI, or AppKit compatibility.

A failed link is evidence only about the exact compiler, linker selection, flags, and GitHub-hosted runner image tested. It must not be generalized to every Clang/LLVM release or to the user's local Windows PC.

## CI validation

The Windows 2025 and Ubuntu 24.04 jobs upload independent JSON observations. The full Python unit-test suite validates result classification and Mach-O header checks. A green workflow means the probe harness completed; the JSON status determines whether the linker operation itself succeeded.

No Apple SDK or Apple developer tools are downloaded or installed by this stage.


## CI result — run #47260677917 (2026-12-04)

Run: https://github.com/actions/runs/47260677917

All seven jobs in the Python tests workflow completed successfully, including the Windows and Ubuntu host inventories, both existing Darwin object probes, both new Darwin dylib link probes, and the full Python test suite. The test suite ran 116 tests and reported `OK`.

The actual link observations from the uploaded JSON reports were:

- Windows 2025: status `darwin_macho_dylib_linked`; Clang 20.1.8's dry-run selected `C:\\Program Files\\LLVM\\bin\\ld64.lld`. The read-only inventory found `ld64.lld` version 20.1.8 on PATH.
- Ubuntu 24.04: status `darwin_macho_dylib_linked`; Clang 18.1.3's dry-run selected `/usr/lib/llvm-18/bin/ld64.lld`. This linker was not found by the inventory's PATH-only command lookup, but the Clang driver resolved and invoked it.
- Both outputs were verified as 64-bit little-endian Mach-O, CPU type `16777223` (`CPU_TYPE_X86_64`), file type `6` (`MH_DYLIB`).
- Both reports explicitly record `apple_sdk_used: false` and `system_libraries_used: false`.

### Conclusion

The tested preinstalled Windows and Ubuntu host Clang toolchains can each link this minimal x86_64 Darwin dylib without an Apple SDK or system libraries. This is stronger than the earlier compile-only object result, but remains a narrow linker capability test. It does not establish application linking, Apple framework or system-library availability, signing, loading, execution, or Xcode compatibility.

The Python tests workflow completed successfully. Other independent workflows triggered for this PR are tracked separately and must not be inferred from this result.

# XB7-10: Foundation header and framework-link boundary

## Purpose

XB7-9 found no structurally plausible macOS SDK candidate in the bounded locations inspected on the tested Windows 2025 and Ubuntu 24.04 runners. XB7-10 separately observes whether a basic Foundation header can be included and whether the host Clang/linker can resolve the Foundation framework.

This is a diagnostic boundary probe, not an attempt to provide a replacement SDK.

## Probe behavior

`scripts/probe_foundation_framework.py` performs two independent observations for target `x86_64-apple-macosx13.0`:

1. Run Clang Objective-C syntax checking on a source file importing `Foundation/Foundation.h`.
2. Ask Clang to link a minimal Darwin dylib with `-framework Foundation`, `-fuse-ld=lld`, and `-nostdlib`. The driver dry-run is captured separately before the actual link attempt.

The output is accepted as a successful framework link only if it is a 64-bit little-endian x86_64 Mach-O dylib (`MH_DYLIB`). The report distinguishes a missing header, a missing framework, other header/link failures, timeouts, and a verified link.

The probe does not set `SDKROOT`, pass an Apple SDK path, download or install an SDK, or use Windows/Linux system libraries as substitutes.

## Interpretation

If both the Foundation header and framework are reported missing, the tested toolchain cannot compile a source file using the Foundation SDK interface or resolve the Foundation framework in that runner configuration. This supports the SDK dependency blocker observed in XB7-9.

A header failure alone does not prove framework linking is impossible; a framework-link failure alone does not prove the header is absent. The two observations remain separate. A successful minimal framework link would still not prove Foundation API/ABI compatibility, app linking, signing, loading, execution, SwiftUI, AppKit, or Xcode compatibility.

A failed probe is evidence only for the exact compiler, linker, flags, and runner image tested.

## CI validation

The probe runs independently on Windows 2025 and Ubuntu 24.04 and uploads one JSON artifact per host. Unit tests validate classification and Mach-O output checks. The overall workflow reports harness/test success separately from the probe's structured capability status.

No Apple SDK or developer tools are downloaded or installed.

## CI result — run #47262187110 (2026-12-04)

Run: https://github.com/actions/runs/47262187110

All 11 jobs in the Python tests workflow completed successfully, including both Foundation boundary probes, both Apple SDK inventory jobs, both host toolchain inventories, both Darwin object/link probes, and the full Python test suite. The suite ran 128 tests and reported `OK`.

Both uploaded probe reports independently recorded the same outcome:

- Windows 2025, Clang 20.1.8: `header_status: foundation_header_not_found`; `link_status: foundation_framework_not_found`; overall `foundation_sdk_dependency_missing`.
- Ubuntu 24.04, Clang 18.1.3: `header_status: foundation_header_not_found`; `link_status: foundation_framework_not_found`; overall `foundation_sdk_dependency_missing`.

The compiler diagnostics explicitly report `Foundation/Foundation.h` as not found. The selected `ld64.lld` reports that the Foundation framework cannot be found. The linker dry-run confirms the Clang driver selected the Darwin linker path; the actual link attempt did not produce a dylib.

### Conclusion

For these exact GitHub-hosted runner images, the host Clang can still emit Darwin objects and link a no-SDK minimal dylib, but it cannot compile against the Foundation header or resolve `-framework Foundation` without an Apple SDK. This confirms the SDK/framework boundary identified in XB7-9 for both tested hosts.

This does not prove that every Clang installation, every Windows PC, or every possible SDK arrangement has the same limitation. It does not establish Foundation ABI/runtime compatibility or full Xcode compatibility. No Apple SDK was supplied, downloaded, or installed.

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

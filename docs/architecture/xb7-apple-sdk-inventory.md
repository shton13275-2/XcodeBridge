# XB7-9: Bounded Apple SDK and framework inventory

## Purpose

XB7-8 established that the tested host Clang installations can link a minimal x86_64 Darwin dylib without an Apple SDK or system libraries. That result does not establish whether an Apple SDK is present or whether Apple frameworks can be resolved.

XB7-9 performs a bounded, read-only inventory of explicitly configured and conventional Apple SDK locations on the tested Windows and Ubuntu GitHub-hosted runners.

## Search boundaries

`scripts/inventory_apple_sdks.py` checks only:

- `SDKROOT`, when set.
- The macOS SDK directories derived from `DEVELOPER_DIR`, when set.
- On macOS hosts only, the conventional Xcode and Command Line Tools SDK directories.
- On Linux hosts, the bounded roots `/opt/SDKs`, `/opt/AppleSDKs`, and `/usr/local/share/SDKs`.

Windows and Linux runners do not receive an unrestricted filesystem scan. The script does not recursively walk directories. It enumerates at most 50 immediate `*.sdk` child directories per configured root. It does not inspect arbitrary user directories or enumerate unrelated environment variables.

For each candidate it checks a small set of structural markers:

- `SDKSettings.plist`
- `usr/include`
- `usr/lib`
- `System/Library/Frameworks`
- Selected framework directories and header directories, including Foundation, CoreFoundation, CoreGraphics, AppKit, UIKit, SwiftUI, Metal, and QuartzCore.

The script reports the paths checked, marker presence, and a conservative structural candidate status. It does not read or execute SDK contents.

## Interpretation

A candidate is marked `looks_like_macos_sdk` only when SDKSettings.plist, `usr/include`, `usr/lib`, and `System/Library/Frameworks` are all present. This is a structural heuristic, not validation of SDK authenticity, completeness, licensing, architecture, ABI, or usability.

A framework directory being present does not prove that its headers or linkable binaries are valid. This inventory does not compile against SDK headers, link a framework, run an application, or test Swift/Objective-C APIs.

A `no_macos_sdk_candidate_found` result means no structurally matching candidate was found in the explicitly bounded roots on that runner. It does not prove that no SDK exists anywhere on the machine or in other environments.

## Safety and reproducibility

The workflow runs separately on Windows 2025 and Ubuntu 24.04 and uploads one JSON observation per runner. It does not download, install, modify, or activate Apple developer tools or SDKs. It does not change the Darling package closure.

The Python unit tests use temporary directories to validate candidate detection, framework marker reporting, non-recursive enumeration, and the 50-child limit.

## Next decision

Use the CI artifacts to determine whether either tested runner exposes a structurally plausible macOS SDK candidate. If neither does, mark SDK-dependent application/framework linking as blocked for these tested runner images. Do not substitute Windows or Linux SDKs, and do not download an Apple SDK without a separate explicit source, licensing, and provenance review.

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

# XcodeBridge

Research project exploring the feasibility of running genuine macOS development tools on Windows through compatibility layers.

> **Current status:** Research prototype. This project does not run Xcode or execute macOS binaries natively on Windows.

## CI efficiency policy

Workflow path filters, per-PR concurrency cancellation, and stage-specific validation are documented in docs/architecture/ci-efficiency.md.

## Current stage

- XB1: Darling architecture research — documented in the project history.
- XB2: Windows / WSL2 feasibility research — documented in the project history.
- XB3-A/B: Read-only Mach-O metadata parser with section and symbol-table inspection.
- XB3-C: Parser boundary hardening and LLVM comparison tooling.
- XB3-D: Static dependency inventory for explicitly supplied Mach-O files, with architecture-aware resolution, ambiguity reporting, FAT slice matching, and cycle detection.
- XB3-E: Adversarial parser validation.
- XB4: Windows host primitives and compatibility-model research. W1–W7 implemented; this does not establish AppKit compatibility.
- XB5: Swift runtime and API evidence probes. Findings are limited to the exact tested toolchains, signatures, and behavior.
- XB6: Bounded Xcode-style bundle inventory, Mach-O dependency analysis, bundle containment reporting, dyld path-token classification, and explicit evidence assessment. Synthetic fixtures only; no actual Xcode.app has been scanned.
- XB7-1: Windows native-loader boundary probe. Confirmed that Windows rejects the tiny Darwin Mach-O fixture with ERROR_BAD_EXE_FORMAT, while the Windows PE control executes.
- XB7-2: Darling Mach-O command-line runtime probe. CI builds an x86_64 Mach-O fixture, validates the Linux native-loader boundary, tests the harness, and executes the fixture using a digest-pinned official Darling package archive on Ubuntu.
- XB7-3: WSL2 host preflight diagnostics plus GitHub-hosted Windows 2025 jobs that boot Ubuntu under WSL2 and execute the pinned Darling Mach-O CLI probe inside that WSL2 guest. The runtime result is accepted only when the harness reports the expected success token and exit code.
- XB7-4 (initial): Darling developer-tool inventory and conditional Swift CLI compile/run probe. Missing tools are recorded as unavailable; only an observed Swift compiler compile and execution can count as a pass.
- XB7-4 first CI observation: the Mach-O fixture passes on Ubuntu and WSL2, but the discovered DarlingCLT `swiftc` shim cannot launch `/Library/Developer/DarlingCLT/usr/bin/swiftc`; no Swift compile/run success has been demonstrated. `xcodebuild` also reports that a full Xcode installation is required. See `docs/architecture/xb7-darling-toolchain-probe.md` and run [47233519177](https://github.com/actions/runs/47233519177).
- XB7-4 diagnostic correction: distinguish `swiftc_launch_failed` from a compiler-reported source/build failure, capture read-only details about the discovered compiler path and neighboring tools, and remove unsupported `xcrun` option probes. Re-run both Darling environments before interpreting the root cause; no Swift compile/run success is claimed yet.
- XB7-4 package investigation: CI #68 completed the expanded read-only scan of the pinned Darling archive in both Ubuntu and WSL2. `darling-cli` contains Mach-O command shims for `swift`, `swiftc`, and `xcrun` under `/usr/libexec/darling/usr/bin/`; the selected `DarlingCLT/usr/bin/swiftc` compiler target is absent. No `swift-driver` or `swift-frontend` payload was observed in the scanned CLI/runtime packages. The two `darling-cli-devenv-gui*` packages also contain no matching Swift tool entries. The Mach-O fixture passes, but Swift compilation remains unavailable; see `docs/architecture/xb7-darling-toolchain-probe.md`.
- XB7-5: independently probe the `clang` command shim, selected developer-directory target, and a minimal C compile/run fixture inside both Ubuntu-hosted Darling and WSL2-hosted Darling. CI run [#47254889565](https://github.com/actions/runs/47254889565) completed successfully across all six jobs. Both environments report `clang_toolchain_missing`: `/usr/bin/clang` is a Mach-O command shim, while `/Library/Developer/DarlingCLT/usr/bin/clang` is absent. The C compile/run was not reached; no Clang compilation success is claimed. The separate Python and Windows API workflows also passed: [#47254889700](https://github.com/actions/runs/47254889700) and [#47254889746](https://github.com/actions/runs/47254889746).
- XB7-6: read-only inventory of all 21 `.deb` packages in the pinned Darling release archive completed in Ubuntu and WSL2. CI run [#47256335791](https://github.com/actions/runs/47256335791) completed all six jobs successfully and uploaded the WSL2 inventory in the runtime observation artifact. The `darling-cli` package contains command shims for Clang, Swift, linker, and Xcode-related commands, but the selected Swift/Clang compiler targets are absent; no in-Darling source compilation or usable Apple SDK was demonstrated. See `docs/architecture/xb7-darling-toolchain-probe.md`.
- XB7-7 (host inventory): read-only inventory passed on Windows 2025 and Ubuntu 24.04 in CI [#47258943230](https://github.com/actions/runs/47258943230); both JSON artifacts were uploaded and the full Python suite passed. Windows runner: Clang/LLVM 20.1.8, MinGW GCC 15.2.0, GNU ld 2.46.0.20260210, and Windows Kits 10 directory roots; no Swift command on PATH. Ubuntu runner: Clang 18.1.3, GCC 13.3.0, Swift 6.4.3, all reporting Linux targets. No Apple SDK was identified. This is runner inventory only, not a report of the user's PC or proof of Darwin compilation. See `docs/architecture/xb7-host-toolchain-inventory.md`.
- XB7-7 host Darwin object generation: Windows 2025 Clang 20.1.8 and Ubuntu 24.04 Clang 18.1.3 emitted a minimal x86_64 Darwin Mach-O object for `x86_64-apple-macosx13.0` without an Apple SDK. CI [#47259502427](https://github.com/actions/runs/47259502427) verified Mach-O magic and CPU type in both outputs. This is compile-only evidence, not application linking or execution. See `docs/architecture/xb7-host-toolchain-inventory.md`.
- XB7-8: read-only linker command inventory plus a bounded attempt to link a minimal Darwin dylib without an Apple SDK or system libraries. Windows 2025 Clang 20.1.8 and Ubuntu 24.04 Clang 18.1.3 both produced verified x86_64 Mach-O `MH_DYLIB` outputs; CI [#47260677917](https://github.com/actions/runs/47260677917) passed all seven Python-workflow jobs and 116 tests. This does not test application/framework linking or execution. See `docs/architecture/xb7-darwin-link-probe.md`.
- XB7-9: bounded, read-only inventory of configured and conventional Apple SDK locations on Windows and Ubuntu. Neither tested runner exposed a structurally plausible macOS SDK candidate in the checked locations; CI [#47261656119](https://github.com/actions/runs/47261656119) passed nine jobs and 122 tests. SDK-dependent application/framework linking remains blocked on these tested runner images pending a compliant SDK environment. See `docs/architecture/xb7-apple-sdk-inventory.md`.
- XB7-10: independently probe the Foundation header and `-framework Foundation` link request on Windows and Ubuntu, without supplying or downloading an Apple SDK. Both runners report `foundation_header_not_found` and `foundation_framework_not_found`; CI [#47262187110](https://github.com/actions/runs/47262187110) passed all 11 jobs and 128 tests. The tested hosts can create Darwin Mach-O objects and a no-SDK dylib, but cannot compile against Foundation or resolve that framework without an SDK. See `docs/architecture/xb7-foundation-framework-boundary.md`.
- XB7-11: documented official Apple SDK distribution routes and published license constraints. The project does not have an identified authorized basis to install Apple SDKs on the existing Windows or Ubuntu runners; SDK-backed application/framework linking remains blocked there. No Apple SDK or developer tool was downloaded or installed. See `docs/architecture/xb7-apple-sdk-license-gate.md`.

## Next stage

- XB8-1 (in progress): integrate two Win32 top-level windows, Cairo visible-HWND rendering, deterministic mouse-to-logical-child hit testing, focus transfer, and close/destroy lifecycle in one host executable. This remains a Windows host integration test, not AppKit or CoreGraphics compatibility. See `docs/architecture/xb8-host-ui-integration.md`.

After XB8-1, connect the existing project-owned logical view tree and event/focus policies to the integrated host path in separately validated steps. Do not claim AppKit parity from host-side behavior.

## Explicit non-claims

No AppKit implementation, Apple Objective-C ABI compatibility, Apple Foundation/CoreFoundation binary compatibility, CoreGraphics API/ABI compatibility, Darwin service compatibility, full dyld compatibility, Xcode IDE launch, or complete Xcode build workflow has been demonstrated. The host-independent view and event models are project-defined models, not reproductions of AppKit semantics.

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
- XB7-3: WSL2 host preflight diagnostics plus GitHub-hosted Windows 2025 jobs that boot Ubuntu under WSL2 and attempt the same pinned Darling Mach-O CLI probe inside that WSL2 guest. The runtime result is accepted only when the harness reports the expected success token and exit code.

See docs/architecture/xb6-evidence-assessment.md, docs/architecture/xb7-native-loader-boundary.md, and docs/architecture/xb7-darling-wsl2-probe.md.

## Next stage

Re-run the WSL2 Darling runtime job after the hosted Windows workspace-path mapping fix, then inspect its artifact and compare the result with the Ubuntu-hosted Darling run. If the minimal fixture passes in both environments, proceed to bounded command-line toolchain checks and then Swift compiler behavior and framework initialization. If it fails, use the uploaded WSL2 logs to isolate package, filesystem, or hosted-runner limitations before expanding scope. GUI startup and Xcode-specific workflows remain separate later investigations.

## Explicit non-claims

No AppKit implementation, Apple Objective-C ABI compatibility, Apple Foundation/CoreFoundation binary compatibility, CoreGraphics API/ABI compatibility, Darwin service compatibility, full dyld compatibility, Xcode IDE launch, or complete Xcode build workflow has been demonstrated. The host-independent view and event models are project-defined models, not reproductions of AppKit semantics.

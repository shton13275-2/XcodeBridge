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
- XB7-4 first CI observation: the Mach-O fixture passes on Ubuntu and WSL2, but the discovered DarlingCLT `swiftc` shim cannot launch `/Library/Developer/DarlingCLT/usr/bin/swiftc`; no Swift compile/run success has been demonstrated. `xcodebuild` also reports that a full Xcode installation is required. See `docs/architecture/xb7-darling-toolchain-probe.md` and run [47233519177](https://github.com/shton13275-2/XcodeBridge/actions/runs/47233519177).
- XB7-4 diagnostic correction: distinguish `swiftc_launch_failed` from a compiler-reported source/build failure, capture read-only details about the discovered compiler path and neighboring tools, and remove unsupported `xcrun` option probes. Re-run both Darling environments before interpreting the root cause; no Swift compile/run success is claimed yet.
- XB7-4 package investigation: the workflow now inspects the file lists of pinned `darling-cli-devenv*.deb` packages in both Ubuntu and WSL2 without installing them, to verify whether the release actually contains Swift compiler tools. This latest workflow change still needs a CI run.

XB7-4 validation run [#58](https://github.com/shton13275-2/XcodeBridge/actions/runs/47241294430) completed successfully across all six jobs, including the Ubuntu and WSL2 Darling probes. Both environments report `swiftc_toolchain_missing`: `/usr/bin/swiftc` is a command shim, while the selected `/Library/Developer/DarlingCLT/usr/bin/swiftc` target is absent. The Mach-O fixture still passes; no Swift source was compiled or executed. The Python test workflow for the same commit also passed (run [#304](https://github.com/shton13275-2/XcodeBridge/actions/runs/47241294374)).

See docs/architecture/xb6-evidence-assessment.md, docs/architecture/xb7-native-loader-boundary.md, and docs/architecture/xb7-darling-wsl2-probe.md.

## Next stage

Investigate the Darling developer-tool package boundary before changing the runtime package set. Compare the exact pinned release package inventory with Darling's documented `cli_dev` build component; do not assume that the component includes Apple's Swift compiler or that a package with a similar name is sufficient. Any Apple Command Line Tools installation path must be assessed against Apple's license terms and must not be downloaded or installed automatically. Keep `xcodebuild` availability separate from Swift compiler availability. GUI startup and Xcode-specific workflows remain separate later investigations.

## Explicit non-claims

No AppKit implementation, Apple Objective-C ABI compatibility, Apple Foundation/CoreFoundation binary compatibility, CoreGraphics API/ABI compatibility, Darwin service compatibility, full dyld compatibility, Xcode IDE launch, or complete Xcode build workflow has been demonstrated. The host-independent view and event models are project-defined models, not reproductions of AppKit semantics.


XB7-4 now checks the actual `swiftc` target selected by `xcode-select`, rather than treating the presence of a `/usr/bin/swiftc` command shim as proof that the compiler is installed. See [the XB7-4 toolchain probe notes](docs/architecture/xb7-darling-toolchain-probe.md) for the current evidence and limitations.

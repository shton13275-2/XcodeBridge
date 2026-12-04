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
- XB7-4 package investigation: CI #68 completed the expanded read-only scan of the pinned Darling archive in both Ubuntu and WSL2. `darling-cli` contains Mach-O command shims for `swift`, `swiftc`, and `xcrun` under `/usr/libexec/darling/usr/bin/`; the selected `DarlingCLT/usr/bin/swiftc` compiler target is absent. No `swift-driver` or `swift-frontend` payload was observed in the scanned CLI/runtime packages. The two `darling-cli-devenv-gui*` packages also contain no matching Swift tool entries. The Mach-O fixture passes, but Swift compilation remains unavailable; see the detailed run evidence below.
- XB7-5: independently probe the `clang` command shim, selected developer-directory target, and a minimal C compile/run fixture inside both Ubuntu-hosted Darling and WSL2-hosted Darling. CI run [#47254889565](https://github.com/actions/runs/47254889565) completed successfully across all six jobs. Both environments report `clang_toolchain_missing`: `/usr/bin/clang` is a Mach-O command shim, while `/Library/Developer/DarlingCLT/usr/bin/clang` is absent. The C compile/run was not reached; no Clang compilation success is claimed. The separate Python and Windows API workflows also passed: [#47254889700](https://github.com/actions/runs/47254889700) and [#47254889746](https://github.com/actions/runs/47254889746).
- XB7-6: read-only inventory of all 21 `.deb` packages in the pinned Darling release archive completed in Ubuntu and WSL2. CI run [#47256335791](https://github.com/actions/runs/47256335791) completed all six jobs successfully and uploaded the WSL2 inventory in the runtime observation artifact. The `darling-cli` package contains command shims for Clang, Swift, linker, and Xcode-related commands, but the selected Swift/Clang compiler targets are absent; no in-Darling source compilation or usable Apple SDK was demonstrated. See `docs/architecture/xb7-darling-toolchain-probe.md`.
- XB7-7 (host inventory complete): read-only inventory passed on Windows 2025 and Ubuntu 24.04 in CI [#47258943230](https://github.com/actions/runs/47258943230); both JSON artifacts were uploaded and the full Python suite passed. Windows runner: Clang/LLVM 20.1.8, MinGW GCC 15.2.0, GNU ld 2.46.0.20260210, and Windows Kits 10 directory roots; no Swift command on PATH. Ubuntu runner: Clang 18.1.3, GCC 13.3.0, Swift 6.4.3, all reporting Linux targets. No Apple SDK was identified. This is runner inventory only, not a report of the user's PC or proof of Darwin compilation. See `docs/architecture/xb7-host-toolchain-inventory.md`.

XB7-4 validation run [#58](https://github.com/shton13275-2/XcodeBridge/actions/runs/47241294430) completed successfully across all six jobs, including the Ubuntu and WSL2 Darling probes. Both environments report `swiftc_toolchain_missing`: `/usr/bin/swiftc` is a command shim, while the selected `/Library/Developer/DarlingCLT/usr/bin/swiftc` target is absent. The Mach-O fixture still passes; no Swift source was compiled or executed. The Python test workflow for the same commit also passed (run [#304](https://github.com/shton13275-2/XcodeBridge/actions/runs/47241294374)).

See docs/architecture/xb6-evidence-assessment.md, docs/architecture/xb7-native-loader-boundary.md, and docs/architecture/xb7-darling-wsl2-probe.md.

## Next stage

XB7-7 host Clang object probe: both Windows 2025 Clang 20.1.8 and Ubuntu 24.04 Clang 18.1.3 successfully emitted an x86_64 Darwin Mach-O object for `x86_64-apple-macosx13.0` without an Apple SDK; CI [#47259502427](https://github.com/actions/runs/47259502427) verified Mach-O magic and CPU type in both outputs. This is compile-only evidence, not application linking or execution. See `docs/architecture/xb7-host-toolchain-inventory.md`. Host compilation must remain separate from in-Darling compilation. Do not download Apple's developer tools or SDKs. Keep host compilation, in-Darling compilation, `xcodebuild`, and Xcode GUI availability as separate claims.

## Explicit non-claims

No AppKit implementation, Apple Objective-C ABI compatibility, Apple Foundation/CoreFoundation binary compatibility, CoreGraphics API/ABI compatibility, Darwin service compatibility, full dyld compatibility, Xcode IDE launch, or complete Xcode build workflow has been demonstrated. The host-independent view and event models are project-defined models, not reproductions of AppKit semantics.


XB7-4 now checks the actual `swiftc` target selected by `xcode-select`, rather than treating the presence of a `/usr/bin/swiftc` command shim as proof that the compiler is installed. See [the XB7-4 toolchain probe notes](docs/architecture/xb7-darling-toolchain-probe.md) for the current evidence and limitations.

- XB7-4 expanded package scan correction: the first run exposed a Bash syntax error caused by doubled backslashes before the `find` grouping parentheses in the YAML literal blocks. Both Ubuntu and WSL2 scan commands were corrected and validated in CI #68. The resulting package inventory is documented in `docs/architecture/xb7-darling-toolchain-probe.md`.


## XB7-5 validation result (2026-12-04)

Run: https://github.com/actions/runs/47254889565

All six jobs completed successfully, including the Ubuntu-hosted Darling and Windows-hosted WSL2 Darling jobs. In both environments:

- `command -v clang` resolves to `/usr/bin/clang`, which is a 12,660-byte x86_64 Mach-O command shim.
- `xcode-select --print-path` selects `/Library/Developer/DarlingCLT/`.
- The selected target `/Library/Developer/DarlingCLT/usr/bin/clang` does not exist.
- `clang --version` reports that Darling failed to execute that missing target.
- The observation is `clang_toolchain_missing`; no C compile/run success token was produced, and the C compile/run test was not reached successfully.

The separate Python test workflow [#47254889700](https://github.com/actions/runs/47254889700) and Windows API probe workflow [#47254889746](https://github.com/actions/runs/47254889746) also completed successfully. CI success validates the probe harness and surrounding checks; it does not mean Clang compiled C code. The existing Darwin Mach-O fixture still demonstrates execution of a prebuilt fixture only, not compilation inside Darling.


XB7-5 confirmed the same missing selected Clang target in Ubuntu-hosted Darling and WSL2-hosted Darling. XB7-6 adds a read-only inventory of compiler, linker, Swift, and SDK-related entries across every `.deb` archive package; it does not install any package. See `docs/architecture/xb7-darling-toolchain-probe.md` for the evidence boundary and validation status.

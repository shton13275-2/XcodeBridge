# XB11 — Swift and Foundation compatibility gates

Stacked on verified XB10 commit e4b8cb413c36a12a2544ff95a14436e1a2f2b960 (draft PR #169).
See [XB10 CI](https://github.com/shton13275-2/XcodeBridge/actions/runs/52524866776).
The pinned Nightly, checksum policy and XB9-126 branch are unchanged.

- XB11-1: Record XB10 CI evidence in its architecture documentation.
- XB11-2: Within Darling, check swiftc discovery and a successful version command; a launcher that cannot execute the real compiler is not a pass.
- XB11-3: Compile an original Swift standard-library fixture, verify the output is a 64-bit x86_64 MH_EXECUTE Mach-O, then execute it with the expected exact output and exit code 0.
- XB11-4: Independently compile and run an original Swift Foundation fixture (NSString and Data). No C-only result substitutes for the Swift import and execution.
- XB11-5: Reuse the existing disposable Linux/WSL2 CI installation and XB10 control fixtures. Upload JSON reports with per-command stdout, stderr, exit and timeout. A missing compiler, failed compile, non-Mach-O output, or failed run makes the Swift compatibility job fail; this is evidence of a compatibility gap, not an infrastructure success.

No SDK, Xcode, Apple toolchain, proprietary cache, credentials or external SDK downloads are added.
Only the verified upstream Nightly is used; the original tests and Python harness are project-authored.
The [existing Apple SDK license gate](xb7-apple-sdk-license-gate.md) remains authoritative.
No claim of Xcode, AppKit, SwiftUI or iOS support follows from these tests.

# XcodeBridge

Research project exploring the feasibility of running genuine macOS development tools on Windows through compatibility layers.

> **Current status:** Research prototype. This project does not run Xcode or execute macOS binaries.

## CI efficiency policy

Workflow path filters, per-PR concurrency cancellation, and stage-specific validation are documented in [docs/architecture/ci-efficiency.md](docs/architecture/ci-efficiency.md).

## Current stage

- XB1: Darling architecture research.
- XB2: Windows / WSL2 feasibility research.
- XB3: Read-only Mach-O metadata parsing, parser hardening, LLVM comparison, and static dependency analysis.
- XB4: Windows host primitives and compatibility-model research. W1–W7 implemented; this does not establish AppKit compatibility.
- XB5: Swift runtime and API evidence probes. Findings are limited to the exact tested toolchains, signatures, and behavior.
- XB6: Bounded Xcode-style bundle inventory, Mach-O dependency analysis, bundle containment reporting, dyld path-token classification, and explicit evidence assessment. Synthetic fixtures only; no actual Xcode.app has been scanned.
- XB7-1: A controlled CI probe compares Windows CreateProcessW behavior for a minimal Darwin Mach-O fixture and a Windows PE control. This tests the native loader boundary only; it does not launch Xcode.

See [XB6-1 inventory](docs/architecture/xb6-bundle-inventory.md), [XB6-2 dependency analysis](docs/architecture/xb6-bundle-dependency-analysis.md), [XB6-3/4 context reporting](docs/architecture/xb6-bundle-context-reporting.md), [XB6-5 evidence assessment](docs/architecture/xb6-evidence-assessment.md), and [XB7-1 native loader probe](docs/architecture/xb7-native-loader-boundary.md).

## Next stage

XB7 must separately test a compatibility-layer process launch, loader initialization, framework/service initialization, GUI startup, and an actual development workflow. An actual Xcode.app bundle and a defined compatibility-layer environment are required before those experiments can be performed.

## Explicit non-claims

No AppKit implementation, Apple Objective-C ABI compatibility, Apple Foundation/CoreFoundation binary compatibility, CoreGraphics API/ABI compatibility, Darwin service compatibility, dyld compatibility, or Xcode launch has been demonstrated. The host-independent view and event models are project-defined models, not reproductions of AppKit semantics.

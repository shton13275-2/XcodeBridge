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
- XB7: Darwin Mach-O, Darling, WSL2, compiler/toolchain and Apple SDK boundary research. Darwin object/dylib emission is not SDK-backed app compilation or execution; the tested runners did not expose an Apple SDK, and the project does not install or redistribute one.
- XB8: Project-owned Win32/Cairo host UI model and lifecycle probes. These are not AppKit, CoreGraphics, or Core Animation implementations.
- XB9-1 through XB9-7: AppKit/Objective-C runtime contract inventory and GNUstep/Linux probes for responder chains, view hierarchy, first-responder transitions, and key-view loop navigation. The probes validate only the pinned GNUstep implementation.
- XB9-8: Synthetic Tab/Shift-Tab NSEvent dispatch through NSApplication -sendEvent:. PR #53 CI passed on commit 0fdec9477f114f47ff90ae6c6febd547072354f1. The probe emitted `XB9_GNUSTEP_KEYBOARD_EVENT_DISPATCH_OK`; the pinned upstream GNUstep GUI suite reported **4,940 passed, 6 skipped sets, 0 failed**, ending with `All OK!`. GNUstep run: [#47528832319](https://github.com/actions/runs/47528832319). Logs artifact: [15936088222](https://github.com/actions/runs/47528832319/artifacts/15936088222). The companion Python, Win32/Cairo, Windows API, and Darwin Mach-O workflows passed; the Darling/WSL2 workflow was still running at the time of this update. This is synthetic GNUstep/Linux evidence only: no physical keyboard, real WindowServer input, macOS accessibility settings, Apple AppKit, Apple ABI equivalence, or Xcode-on-Windows execution was tested.
- Next priority: consolidate remaining AppKit event-routing checks into larger, behavior-oriented probes, then move to text input, drawing, and Xcode dependency blockers instead of creating many isolated model-only tests.

## Explicit non-claims

No Apple AppKit implementation, Apple Objective-C ABI compatibility, Apple Foundation/CoreFoundation binary compatibility, CoreGraphics API/ABI compatibility, Darwin service compatibility, full dyld compatibility, Xcode IDE launch, or complete Xcode build workflow has been demonstrated. The host-independent view and event models are project-defined models, not reproductions of AppKit semantics. Apple SDK installation/copying/caching on Windows or Linux CI is outside the project's current policy.

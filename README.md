# XcodeBridge

Research project exploring the feasibility of running genuine macOS development tools on Windows through compatibility layers.

> **Current status:** Research prototype. This project does not run Xcode or execute macOS binaries.

## CI efficiency policy

Workflow path filters, per-PR concurrency cancellation, and stage-specific validation are documented in [docs/architecture/ci-efficiency.md](docs/architecture/ci-efficiency.md).

## Current stage

- XB1: Darling architecture research — documented in the project history.
- XB2: Windows / WSL2 feasibility research — documented in the project history.
- XB3-A/B: Read-only Mach-O metadata parser with section and symbol-table inspection.
- XB3-C: Parser boundary hardening and LLVM comparison tooling.
- XB3-D: Static dependency inventory for explicitly supplied Mach-O files, with architecture-aware resolution, ambiguity reporting, FAT slice matching, and cycle detection.
- XB3-E: Adversarial parser validation. The expanded Python suite passed all 42 tests; LLVM metadata comparison also passed on the recorded baseline.

### XB4 — Windows host primitives and compatibility-model research

**W1–W7 are implemented and their recorded PR-head CI checks passed.** This closes the current XB4 work plan; it does not establish AppKit compatibility.

| Work | Scope | Recorded validation |
|---|---|---|
| W1 | Two-window Win32 HWND lifecycle observation | Windows API run 47021488317 |
| W2 | Host-independent logical view tree, attachment, coordinates, hit testing, clipping, dirty rectangles | Windows API run 47022722870 |
| W3 | Deterministic Win32 input normalization | Windows API run 47023565652 |
| W4 | Normalized input routed into the logical view hierarchy | Dispatch 47025072839; Python 47025073008; Mach-O LLVM 47025072919; Windows API 47025072945 |
| W5 | Explicit event outcomes: pass, handle-and-continue, handle-and-stop | Event propagation 47026811031; Python 47026811202; dispatch regression 47026811166; Mach-O LLVM 47026811075 |
| W6 | Focus lifecycle; clear focus when focused nodes/ancestors are hidden or focused subtrees detached | Windows MSVC runs 47027253839 and 47027384929 |
| W7 | Caller-supplied focus traversal order, forward/reverse movement, wrapping, and filtering | Windows MSVC run 47027547349 |

The Windows probes confirmed selected host-side APIs on the tested Windows x64 runner. These results are not Apple framework implementations.

### XB5 — Swift runtime and API compatibility

- XB5-1: Windows Swift 6.4.3 Foundation probe and runtime inventory.
- XB5-3: Darwin evidence capture targeting x86_64-apple-macosx13.0; comparison baseline only.
- XB5-4: Public Swift ABI evidence comparing Windows DLL exports and Darwin dylib symbols.
- XB5-5: Narrow runtime layout, scalar-call, record-passing, and bidirectional C-bridge probes; not general ABI proof.
- XB5-6: Assembly evidence for three C-callable Swift entrypoints; not a general calling-convention specification.

### XB6 — Xcode dependency analysis

- XB6-1: Bounded, read-only filesystem inventory of an explicitly supplied Xcode-style bundle.
- XB6-2: Connects the inventory to the existing Mach-O parser and dependency graph analyzer.
- XB6-3: Reports filesystem containment relationships between Mach-O files and recognized bundle directories.
- XB6-4: Classifies @rpath, @loader_path, and @executable_path context requirements without emulating dyld.
- XB6-5: Adds a consolidated evidence assessment with coverage, parse, dependency-resolution, and explicit runtime-compatibility boundaries.

All XB6 validation so far uses synthetic fixtures. No actual Xcode.app bundle has been scanned. See the [XB6-1 inventory](docs/architecture/xb6-bundle-inventory.md), [XB6-2 dependency analysis](docs/architecture/xb6-bundle-dependency-analysis.md), [XB6-3/4 context report](docs/architecture/xb6-bundle-context-reporting.md), and [XB6-5 evidence assessment](docs/architecture/xb6-evidence-assessment.md).

## Next stage

XB7 is the controlled Xcode launch experiment. It must distinguish bundle inspection, process creation, loader success, framework initialization, and usable GUI startup as separate milestones. A static report alone is not a launch-readiness signal.

## Explicit non-claims

No AppKit implementation, Apple Objective-C ABI compatibility, Apple Foundation/CoreFoundation binary compatibility, CoreGraphics API/ABI compatibility, Darwin service compatibility, dyld compatibility, or Xcode launch has been demonstrated. The host-independent view and event models are project-defined models, not reproductions of AppKit semantics.

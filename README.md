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

The Windows probes confirmed that selected GNUstep Foundation/CoreBase/Objective-C runtime APIs, a narrow Swift 6.4.3 Foundation program, and selected Cairo/GDI+ host-side drawing probes can compile, link, and run on the tested Windows x64 runner. These results apply only to the tested APIs, toolchains, runner configuration, and behavior. They are not Apple framework implementations.

See:
- [XB4 completion and evidence boundaries](docs/architecture/xb4-completion.md)
- [XB4 compatibility landscape](docs/architecture/xb4-compatibility-landscape.md)
- [XB4 API probe plan](docs/architecture/xb4-api-probe-plan.md)
- [XB4 focus traversal model](docs/architecture/xb4-focus-traversal.md)

### XB5 — Swift runtime and API compatibility

- XB5-1: Windows Swift runtime inventory implemented. Swift 6.4.3 Foundation probe, Python tests, Mach-O LLVM cross-check, and Windows API workflow passed on PR head `bd0cb17`. The report records actual import-path fields and resolves PE imports against existing Swift runtime directories. See [XB5 Swift runtime inventory](docs/architecture/xb5-swift-runtime-inventory.md).
- XB5-3: Darwin evidence capture added for the same Foundation probe, targeting `x86_64-apple-macosx13.0`. It records the Apple toolchain version, target metadata, linked dylib dependencies, global symbols, and runtime library paths. This captures a comparison baseline; it does not by itself prove cross-platform ABI compatibility. See [XB5 Darwin inventory](docs/architecture/xb5-darwin-inventory.md).
- XB5-4: Added a public Swift ABI probe for a frozen record, a Swift function, and a C-named export. CI captures Windows DLL exports/headers and Darwin dylib symbols/headers, then generates a paired evidence report. The report explicitly records compiler/platform/object-format differences and makes no compatibility claim. See [XB5 ABI diff analysis](docs/architecture/xb5-abi-diff-analysis.md).
- XB5-5: Executed Swift layout, scalar-call, record-passing, and bidirectional C-bridge probes on Windows x64 and Darwin x86_64. PR #18 implementation CI passed (Python run 47046833846; Windows API run 47046833858; Mach-O LLVM run 47046833860). The comparison artifact reports matching layouts and runtime results for every included probe. Windows used Swift 6.4.3; Darwin used Apple Swift 6.3.3. This is a narrow behavior sample, not proof of general ABI compatibility. See [XB5 ABI runtime behavior](docs/architecture/xb5-abi-runtime-behavior.md).
- XB5-6: Captures unoptimized x86_64 assembly for three C-callable Swift entrypoints and inspects the compiler-generated thunks that forward into native Swift functions. The assembly report is evidence for these exact signatures and toolchain builds, not a general calling-convention specification. See [XB5 calling-convention assembly](docs/architecture/xb5-calling-convention-assembly.md).

### XB6 — Xcode dependency analysis

- XB6-1: Adds a bounded, read-only filesystem inventory for an explicitly supplied Xcode-style application bundle. It classifies bundle directories, identifies Mach-O files by magic, and records resource and toolchain path roles. It does not follow symlinks, parse dependencies, or run binaries. Synthetic fixture tests only; no actual Xcode.app bundle has been scanned. See [XB6 bundle inventory](docs/architecture/xb6-bundle-inventory.md).

## Next stage

Next: XB6-2 will feed discovered Mach-O paths into the existing static Mach-O parser and dependency inventory, while preserving architecture slices and unresolved-path reporting. A real Xcode.app scan is still required before making claims about Xcode's actual dependency graph.

## Explicit non-claims

No AppKit implementation, Apple Objective-C ABI compatibility, Apple Foundation/CoreFoundation binary compatibility, CoreGraphics API/ABI compatibility, Darwin service compatibility, dyld compatibility, or Xcode launch has been demonstrated. The host-independent view and event models are project-defined models, not reproductions of AppKit semantics.

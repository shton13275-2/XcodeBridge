# XcodeBridge

Research project exploring the feasibility of running genuine macOS development tools on Windows through compatibility layers.

> **Current status:** Research prototype. This project does not run Xcode or execute macOS binaries.

## CI efficiency policy

Workflow path filters, per-PR concurrency cancellation, and the stage-specific validation policy are documented in [docs/architecture/ci-efficiency.md](docs/architecture/ci-efficiency.md). This avoids duplicate push/PR runs and skips unrelated regression workflows while retaining manual dispatch and applicable tests.

## Current stage

- XB1: Darling architecture research — documented in the project history.
- XB2: Windows / WSL2 feasibility research — documented in the project history.
- XB3-A/B: Read-only Mach-O metadata parser with section and symbol-table inspection.
- XB3-C: Parser boundary hardening and LLVM comparison tooling. The comparison helper normalizes and compares supported fields instead of relying only on successful tool exit codes.
- XB3-D: Static dependency inventory for explicitly supplied Mach-O files, with architecture-aware resolution, ambiguity reporting, FAT slice matching, and cycle detection.
- XB3-E: Adversarial parser validation. The expanded Python suite passed all 42 tests, and the thin ARM64 LLVM metadata comparison matched on repeated CI runs, including the latest baseline (Python run 47003902598; LLVM run 47003902592).
- XB4-W1: Added a two-window Win32 HWND lifecycle observation probe covering create/show/hide/move/resize/focus/paint/close/destroy notifications. Windows CI run 47021488317 passed. This is host-primitive evidence only and does not claim NSWindow or AppKit compatibility.
- XB4-W2: Added a host-independent logical view-tree model probe for parent/child attachment, cycle rejection, coordinate conversion, sibling z-order hit testing, parent clipping, and dirty-rectangle propagation. The dedicated Windows CI job passed in run 47022303454 and emitted XB4_LOGICAL_VIEW_TREE_PROBE_OK. It creates no HWND per logical view and does not claim NSView compatibility.
- XB4-W3: Added a deterministic Win32 input-normalization probe for mouse movement/buttons, key transitions, modifier tracking, UTF-16 code units, focus transitions, and event ordering. Both PR workflow run 47023565652 and push workflow run 47023541250 passed. This validates deterministic Win32 message-field conversion only; it does not claim NSEvent or AppKit compatibility.
- XB4-W4: Added a host-independent input-to-view dispatch model connecting normalized pointer/key/text records to a logical view hierarchy. Dedicated dispatch CI (47025072839), Python tests (47025073008), Mach-O LLVM cross-check (47025072919), and the full Windows API workflow (47025072945) all passed on PR head c95f65685d2bf2648be317a79f30df3bc712c66e. PR #9 remains Draft and unmerged. See docs/architecture/xb4-input-view-dispatch.md.
- XB4-W6: Added a host-independent focus lifecycle model that clears focus when a focused view or ancestor is hidden or when the focused subtree is detached; validates visible/attached focus assignment and idempotent transitions. Dedicated Windows MSVC run 47027253839 passed compilation, all eight assertions, and artifact upload. See docs/architecture/xb4-focus-lifecycle.md.
- XB4-W7: Added a host-independent focus traversal model with caller-supplied order, forward/reverse wrapping, hidden/detached/non-focusable filtering, and safe empty-order handling. Dedicated Windows MSVC validation is pending. See docs/architecture/xb4-focus-traversal.md.
- XB4-W5: Added a host-independent event propagation model with pass, handle-and-continue, and handle-and-stop outcomes. Dedicated Windows CI run 47026184972 passed on the current PR head, including compilation, execution, and artifact upload. The broader XB4 Windows API and other PR checks are still pending. PR #10 remains Draft and unmerged. See docs/architecture/xb4-event-propagation.md.
- XB4: Compatibility-layer research and source-level API probes. GNUstep Foundation, CoreBase, and Objective-C runtime probes passed on Windows x64. The Swift 6.4.3 Foundation probe also compiled, linked, and ran successfully (SWIFT_FOUNDATION_PROBE_OK; CI run 47012468874). XB4-2 includes Windows GDI+ and Cairo backend-candidate probes. The Cairo Win32 HDC-backed DIB probe passed CI run 47017618701. The visible-HWND Cairo probe passed PR CI run 47018711456 and push CI run 47018709161, emitting CAIRO_WIN32_HWND_PROBE_OK. These probes do not implement CoreGraphics or establish Apple API/ABI compatibility. See docs/architecture/xb4-compatibility-landscape.md, docs/architecture/xb4-api-probe-plan.md, and docs/architecture/xb4-coregraphics-probe.md.

XB4 evidence is intentionally classified as host primitives or project-owned models. No AppKit implementation, Apple binary compatibility, or Xcode launch has been demonstrated.

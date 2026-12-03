# XcodeBridge

Research project exploring the feasibility of running genuine macOS development tools on Windows through compatibility layers.

> **Current status:** Research prototype. This project does not run Xcode or execute macOS binaries.

## Current stage

- XB1: Darling architecture research — documented in the project history.
- XB2: Windows / WSL2 feasibility research — documented in the project history.
- XB3-A/B: Read-only Mach-O metadata parser with section and symbol-table inspection.
- XB3-C: Parser boundary hardening and LLVM comparison tooling. The comparison helper normalizes and compares supported fields instead of relying only on successful tool exit codes.
- XB3-D: Static dependency inventory for explicitly supplied Mach-O files, with architecture-aware resolution, ambiguity reporting, FAT slice matching, and cycle detection.
- XB3-E: Adversarial parser validation. The expanded Python suite passed all 42 tests, and the thin ARM64 LLVM metadata comparison matched on repeated CI runs, including the latest baseline (Python run 47003902598; LLVM run 47003902592).
- XB4: Compatibility-layer research and source-level API probes. GNUstep Foundation, CoreBase, and Objective-C runtime probes passed on Windows x64. The Swift 6.4.3 Foundation probe also compiled, linked, and ran successfully (`SWIFT_FOUNDATION_PROBE_OK`; CI run 47012468874). XB4-2 includes a Windows GDI+ backend-candidate probe for bitmap fills, 2D translation, path stroking, and pixel readback; CI run 47013282108 passed and emitted `GDI_PLUS_BACKEND_PROBE_OK`. A second Cairo probe checks its Win32 surface build feature and the same raster/transform/path subset on Windows; CI run 47013906706 passed. The Cairo Win32 HDC-backed DIB probe passed in CI run 47017618701 and emitted CAIRO_WIN32_HDC_PROBE_OK. A separate visible-HWND probe tests Cairo drawing during WM_PAINT and client-area pixel readback. It passed both push CI run `47018709161` and PR CI run `47018711456`; the PR job emitted `CAIRO_WIN32_HWND_PROBE_OK` and uploaded artifact `15677658654`. A follow-up Win32 window-message probe has been added to test controlled `WM_SIZE`, `WM_KEYDOWN`, `WM_MOUSEMOVE`, `WM_CLOSE`, and `WM_DESTROY` dispatch; its CI result is pending. Neither probe implements CoreGraphics or establishes Apple API/ABI compatibility. See [XB4 Compatibility Landscape](docs/architecture/xb4-compatibility-landscape.md), [XB4 API Probe Plan](docs/architecture/xb4-api-probe-plan.md), and [XB4-2 CoreGraphics Probe](docs/architecture/xb4-coregraphics-probe.md).


- XB4-2 follow-up: added a Cairo Win32 HDC surface integration probe using a Windows memory device context and DIB section. It checks fill, translated fill, path stroke, and pixel readback through Cairo's Win32 surface API. The HDC probe passed CI run 47017618701. Visible HWND presentation is now under test; CoreGraphics API/ABI compatibility remains unverified. See [XB4-2 CoreGraphics Probe](docs/architecture/xb4-coregraphics-probe.md).


- XB4 windowing follow-up: `tests/xb4/win32_window_message_probe.c` creates a visible Win32 HWND and tests a bounded message pump using explicitly posted test messages for size, key-down, mouse-move, close, and destroy. The test uses synthetic queue messages only; it does not test physical input or AppKit semantics. CI status is pending. See [XB4 Window Message Probe](docs/architecture/xb4-windowing-event-probe.md).

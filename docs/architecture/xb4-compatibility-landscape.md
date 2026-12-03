# XB4: macOS Framework Compatibility Landscape

## Status

- Stage: XB4 research started
- Scope: Windows-hosted compatibility components and their API/ABI limits
- Result: Existing Windows projects provide useful building blocks for Objective-C, Foundation-like APIs, CoreFoundation-like APIs, and dispatch. No reviewed source establishes drop-in compatibility with Apple's complete frameworks or the ability to run Xcode.
- Implementation: Research/documentation only. No third-party runtime or framework has been vendored or integrated.

## Executive summary

A Windows implementation does not need to start from zero for every macOS API family. The GNUstep Windows MSVC toolchain documents a native Windows x64/ARM64 build using Visual Studio's toolchain and LLVM/Clang. Its listed components include GNUstep Base (Foundation), GNUstep CoreBase (CoreFoundation), libobjc2 (the GNUstep 2.0 Objective-C runtime), and libdispatch. It can optionally build GNUstep GUI (AppKit), but its README explicitly labels AppKit support experimental.

This is a source/API compatibility route, not evidence that Apple's macOS frameworks can be loaded as-is. The GNUstep runtime is identified as `gnustep-2.0`, not Apple's Objective-C runtime ABI. XcodeBridge must not assume that an Apple-compiled binary can link to or run against these libraries without additional ABI, runtime, and behavior work.

## Component findings

### Foundation

**Potential building blocks**

1. **GNUstep Base** is included in the Windows MSVC toolchain and is described there as the Foundation library.
2. **Swift Corelibs Foundation** is an official Swift project for non-Darwin platforms. Its documentation explicitly describes Windows build support, with extra native dependencies required for a standalone build.
3. Swift's current Foundation architecture separates shared Swift Foundation modules from Corelibs compatibility APIs. The project says the latter is best-effort compatible because its implementation differs from Apple's Objective-C implementation.

**Implication**

Foundation-like source APIs are the most promising starting point for a compatibility prototype. However, XcodeBridge must measure API coverage and behavioral differences per symbol. The existence of a Foundation module does not provide Apple's complete Foundation implementation, Objective-C bridging behavior, private APIs, or binary compatibility.

Sources:
- GNUstep Windows MSVC toolchain: https://github.com/gnustep/tools-windows-msvc
- Swift Corelibs Foundation: https://github.com/swiftlang/swift-corelibs-foundation
- Swift source-code overview: https://www.swift.org/documentation/source-code/

### CoreFoundation

The GNUstep Windows toolchain lists GNUstep CoreBase as its CoreFoundation component. This is evidence of a Windows-buildable CoreFoundation-oriented library, not proof that it matches Apple's CoreFoundation ABI or all of its semantics.

**Implication**

Treat CoreBase as a candidate for API-level experiments only. First create a symbol/header inventory and test common type, ownership, callback, string, collection, run-loop, and bridging behaviors. Do not use it as a drop-in replacement for Apple's CoreFoundation in an Apple-built binary unless ABI compatibility is independently demonstrated.

Source:
- GNUstep Windows MSVC toolchain: https://github.com/gnustep/tools-windows-msvc

### Objective-C runtime

The Windows toolchain includes libobjc2 and explicitly selects the `gnustep-2.0` runtime. The libobjc2 project describes multiple runtime ABIs, including GCC and GNUstep ABIs, and documents Windows CI.

**Implication**

This makes compiling and running Objective-C 2.0 source on Windows a demonstrated project goal of the GNUstep toolchain. It does not establish compatibility with Apple's Objective-C runtime ABI, runtime metadata, selectors/classes expected by Apple frameworks, or Apple-specific runtime extensions. Runtime compatibility needs a separate ABI study.

Sources:
- GNUstep Windows MSVC toolchain: https://github.com/gnustep/tools-windows-msvc
- libobjc2: https://github.com/gnustep/libobjc2

### AppKit

The Windows toolchain can optionally build GNUstep GUI, which it labels as AppKit, but its README explicitly says support is experimental. Darling also reimplements AppKit based on Cocotron as part of its Linux macOS-compatibility environment; Darling's own documentation lists the Xcode GUI among known non-functional applications.

**Implication**

AppKit is a major risk area. Header/API presence is not enough: Xcode's UI depends on windowing, event dispatch, text input, accessibility, menus, drag-and-drop, rendering, services, and many framework interactions. No reviewed evidence shows a Windows AppKit implementation that can run Xcode's GUI.

Sources:
- GNUstep Windows MSVC toolchain: https://github.com/gnustep/tools-windows-msvc
- Darling README: https://github.com/darlinghq/darling
- Darling known non-functional software: https://docs.darlinghq.org/known-nonfunctional-software.html

### CoreGraphics / Quartz drawing

The reviewed Windows GNUstep toolchain component list does not identify an Apple CoreGraphics-compatible library. GNUstep GUI has its own GUI/backend dependencies, while Darling's project describes ongoing framework reimplementations and an initial Metal backend; neither fact establishes a Windows CoreGraphics implementation.

**Implication**

CoreGraphics remains an unresolved compatibility area. XB4-2 first tested Windows GDI+ as a host-side drawing primitive for bitmap fills, a 2D translation, path stroking, and pixel readback; that probe passed CI. A second probe evaluates Cairo on Windows, including its advertised Win32 surface feature and the same in-memory raster/transform/path subset; CI passed on run `47013906706`. A follow-up exercises `cairo_win32_surface_create` over an HDC-backed DIB section and passed in CI run `47017618701`, including pixel readback. A separate visible-HWND probe creates a real top-level Win32 window and paints through its `WM_PAINT` HDC. It passed PR CI run `47018711456`, emitted `CAIRO_WIN32_HWND_PROBE_OK`, and uploaded artifact `15677658654`. A separate Win32 window-message probe is now added to test a controlled message pump; its CI result is pending. Both are backend-candidate experiments only: neither exposes CoreGraphics headers or symbols nor establishes matching coordinate, color-space, compositing, ownership, PDF, or ABI semantics. Do not equate a GUI backend or a drawing API with CoreGraphics compatibility. The next investigation should inventory the CoreGraphics symbols and data types required by representative Xcode components, then classify each as available, emulatable, or a blocker.

Sources:
- Apple Core Graphics: https://developer.apple.com/documentation/coregraphics
- Windows GDI+: https://learn.microsoft.com/en-us/windows/win32/gdiplus/-gdiplus-gdi-start
- XcodeBridge XB4-2 probe plan: docs/architecture/xb4-coregraphics-probe.md

Sources:
- GNUstep Windows MSVC toolchain: https://github.com/gnustep/tools-windows-msvc
- Darling README: https://github.com/darlinghq/darling

## Important distinction: API compatibility vs ABI compatibility

These are separate targets:

- **Source/API compatibility:** source code can compile against a similarly named header and library.
- **Behavioral compatibility:** the implementation behaves like the expected Apple API at runtime.
- **ABI compatibility:** compiled code agrees on calling conventions, object layout, symbol names, runtime metadata, ownership rules, and binary interfaces.
- **System compatibility:** required Darwin services, Mach IPC, launch services, security, filesystem behavior, graphics, and other OS facilities exist.

A successful Objective-C or Swift build on Windows proves only the build path exercised by that test. It does not prove that an Apple-compiled Xcode component can load or run.

## Candidate architecture for XcodeBridge

The following is a research architecture, not an implementation commitment:

1. **Windows-native compiler/runtime base:** evaluate the GNUstep Windows MSVC toolchain for Objective-C source experiments and its documented dependencies.
2. **Swift Foundation layer:** evaluate Swift Corelibs Foundation for portable Swift-level Foundation functionality, keeping it distinct from Objective-C Foundation bridging.
3. **Compatibility shim layer:** implement only explicitly inventoried APIs, with per-symbol status and tests. Avoid claiming framework-wide compatibility.
4. **Graphics layer:** research CoreGraphics/Quartz requirements independently; do not assume GNUstep GUI or a generic Windows drawing API is interchangeable.
5. **AppKit/UI layer:** defer until the runtime, event, graphics, and windowing dependencies are mapped. The available Windows GNUstep GUI support is experimental.
6. **Mach-O and loader work:** keep separate. Passing framework API tests does not authorize or implement loading Apple binaries.

## Initial compatibility matrix

| Component | Existing Windows evidence | Current assessment |
|---|---|---|
| Foundation | GNUstep Base in Windows toolchain; Swift Corelibs Foundation documents Windows builds | Candidate for source/API experiments; not Apple's full implementation |
| CoreFoundation | GNUstep CoreBase listed in Windows toolchain | Candidate; ABI and behavioral parity unverified |
| Objective-C runtime | libobjc2 with GNUstep 2.0 runtime; Windows CI/toolchain support | Objective-C source support exists; Apple runtime ABI parity unverified |
| AppKit | Optional GNUstep GUI build | Explicitly experimental; unsuitable to assume Xcode GUI support |
| CoreGraphics | Windows GDI+ is available as a native 2D drawing API; XB4-2 adds a limited backend-candidate probe | Host-side raster/vector primitive only; no CoreGraphics API/ABI compatibility established |
| Darwin services / Mach | Darling reimplements these on Linux, not as a Windows-native runtime | Separate OS compatibility problem |

## Next research tasks

1. Build a symbol-level Foundation/CoreFoundation inventory from public headers and identify overlaps among GNUstep Base, CoreBase, and Swift Corelibs Foundation.
2. Inspect libobjc2's Windows ABI and compare only documented runtime contracts; do not infer Apple ABI compatibility from Objective-C language support.
3. Expand the CoreGraphics/Quartz symbol inventory; compare GDI+ and Cairo against required path, transform, image, color, clipping, compositing, and PDF behavior. Current probes cover only a narrow raster/vector subset. The in-memory Cairo probe and HDC-backed Win32 surface integration probe passed; visible-HWND presentation is the next validation boundary.
4. Map AppKit dependencies and identify which gaps are framework gaps versus missing Darwin services.
5. Create small, legally sourced, source-level compatibility probes. Record compiler, SDK, library versions, test output, and unsupported APIs.
6. Keep the project status explicit: no Xcode launch, full framework compatibility, or Apple binary execution has been demonstrated.

## Research references

- GNUstep Windows MSVC Toolchain: https://github.com/gnustep/tools-windows-msvc
- GNUstep Base documentation: https://home.gnustep.org/resources/documentation/Developer/Base/Reference/Base.html
- GNUstep libobjc2: https://github.com/gnustep/libobjc2
- Swift Corelibs Foundation: https://github.com/swiftlang/swift-corelibs-foundation
- Swift source-code overview: https://www.swift.org/documentation/source-code/
- Darling: https://github.com/darlinghq/darling
- Darling known non-functional software: https://docs.darlinghq.org/known-nonfunctional-software.html


### Cairo Win32 surface integration follow-up

A dedicated probe has been implemented to create a Windows memory device context (HDC), select a top-down 32-bit DIB section into it, and ask Cairo to create a Win32 surface over that HDC. It then checks pixel memory after Cairo performs a solid fill, an affine translation, and a path stroke. The probe has not yet passed CI: run `47016303196` failed during compilation because of an extra shell continuation backslash. Commit `eb23ea66f401c6981e11a68fcebc2426b715e88a` corrects the command; the next CI run must validate it.

This remains off-screen HDC integration evidence. It does not establish visible HWND presentation, desktop composition, input/event integration, CoreGraphics symbols, or AppKit compatibility. See `docs/architecture/xb4-coregraphics-probe.md` for the probe contract and CI status.


## Win32 window message dispatch follow-up

The visible-HWND Cairo probe passed, so the next narrow boundary is message delivery to a native Win32 window procedure. The new `tests/xb4/win32_window_message_probe.c` creates and shows an HWND, posts known `WM_SIZE`, `WM_KEYDOWN`, `WM_MOUSEMOVE`, and `WM_CLOSE` messages, and checks the resulting `WM_DESTROY` callback through `PeekMessageW` / `DispatchMessageW`. It deliberately uses synthetic posted messages rather than physical keyboard or pointer input.

This is evidence about the Win32 message queue and window procedure only. It does not establish equivalence with AppKit's event model, `NSEvent`, `NSApplication`, responder chain, run loop, IME, focus, accessibility, or macOS window-server behavior. See [XB4 Window Message Probe](xb4-windowing-event-probe.md).

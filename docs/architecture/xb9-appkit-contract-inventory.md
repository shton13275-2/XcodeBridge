# XB9-3: AppKit contract inventory

## Purpose and evidence rules

This stage compares the minimum AppKit application lifecycle documented by Apple with the public GNUstep GUI source tree. It is an inventory, not a compatibility certification.

Evidence labels used here:

- **Apple-documented:** behavior/API appears in Apple's public AppKit documentation.
- **GNUstep source present:** a corresponding GNUstep source implementation file exists in the inspected upstream tree.
- **GNUstep test present:** a test source file or test directory entry exists in the inspected upstream tree. This does not mean this project ran that test.
- **Known gap:** an upstream GNUstep API-gap audit identifies the API family as absent or implementation as incomplete.
- **Unverified:** source presence alone does not establish semantic, rendering, ABI, OS integration, or Xcode compatibility.

Inspected GNUstep repository: https://github.com/gnustep/libs-gui
Inspected tree revision: `2c6eaf39892e1942c57a434b59979cc48b9dc9ec` (tree SHA from the GitHub API at inspection time).
The upstream `Documentation/API-GAP-ANALYSIS.md` identifies its own audit date as 2026-07-21, GNUstep revision `gui-0_32_0` (`4c1687d2b`), and Cocoa reference as Xcode 26.3 macOS SDK headers. This is an upstream source-level audit, not an Apple statement and not an audit independently reproduced by XcodeBridge. Its stated exclusions include binary, rendering, accessibility, and behavioral equivalence.

## Apple-documented application lifecycle

Apple's current public documentation describes these responsibilities:

1. `NSApplication` is the singleton application object. It manages the main event loop, app windows and menus, distributes events, and receives app-level notifications. Events from the window server are represented as `NSEvent` and delivered to the relevant `NSWindow`.
2. `NSWindow` places views in a window area and accepts/distributes mouse and keyboard events. It maintains a first responder and supports key-view navigation.
3. `NSView` provides the view hierarchy, drawing, hit testing, and view-level event handling.
4. `NSResponder` participates in event and action delivery through the responder chain. First-responder eligibility is a distinct contract from merely storing a focus pointer.
5. `NSEvent` represents input events delivered through AppKit. Event handling includes mouse, keyboard, gestures, and other input categories.
6. Text input is more than key-down callbacks: views can participate in the text input system through text-input context/client contracts.
7. Menus and actions participate in command routing and key-equivalent behavior; they are not just painted controls.

Apple references:
- NSApplication: https://developer.apple.com/documentation/appkit/nsapplication
- NSWindow: https://developer.apple.com/documentation/appkit/nswindow
- NSWindow.firstResponder: https://developer.apple.com/documentation/appkit/nswindow/firstresponder
- NSResponder: https://developer.apple.com/documentation/appkit/nsresponder
- NSView: https://developer.apple.com/documentation/appkit/nsview
- Event Handling: https://developer.apple.com/documentation/appkit/event-handling
- Mouse, Keyboard, and Trackpad: https://developer.apple.com/documentation/appkit/mouse-keyboard-and-trackpad

## Contract matrix

| Contract area | Apple public contract | GNUstep evidence in inspected tree | Assessment |
|---|---|---|---|
| Application singleton and event loop | `NSApplication` owns app event loop, windows/menus, event distribution and app lifecycle notifications | `Source/NSApplication.m`; tests under `Tests/gui/NSApplication/` | Source and tests exist. Apple lifecycle/event-server parity is not established. |
| Window management | `NSWindow` owns on-screen window behavior, view placement, event dispatch, first responder and key-view loop | `Source/NSWindow.m`; tests under `Tests/gui/NSWindow/` | Source and tests exist. Window-server integration and Apple window semantics remain unverified. |
| View hierarchy and drawing | `NSView` hierarchy, coordinate conversion, invalidation/display, clipping and hit testing | `Source/NSView.m`; tests under `Tests/gui/NSView/` including hit-test/rendering-related test files | Broad source/test coverage exists. Pixel/rendering parity and CoreGraphics behavior are not established. |
| Responder chain | `NSResponder` event/action routing and first-responder acceptance | `Source/NSResponder.m`; tests include `chain.m`, `firstResponder.m`, `firstResponderValidation.m`, `gestureEvents.m` | Direct candidate tests exist. Exact Apple behavior and all event/action edge cases are unverified. |
| Input event representation | `NSEvent` and event-specific mouse/keyboard/gesture delivery | `Source/NSEvent.m`; tests under `Tests/gui/NSEvent/` | Source/test presence only; OS input translation and full event semantics unverified. |
| Key-view navigation | `NSWindow` first responder and key-view loop; `NSView` key-view eligibility and next/previous view relations | `NSWindow.m`, `NSView.m`; upstream API gap audit does not identify the entire key-view family as absent | Candidate APIs likely exist in source surface, but no Apple-comparative behavioral test was run in this project. |
| Text input and editing | AppKit text input context/client, text system, editing and selection behavior | `Source/NSTextView.m`; tests under `Tests/gui/NSTextView/` | Legacy text system source/tests exist. Modern TextKit 2 is identified as a major missing family by the upstream API-gap audit. |
| Menus and action routing | Menus, menu items, action dispatch and key equivalents | `Source/NSMenu.m`; tests under `Tests/gui/NSMenu/` | Core menu implementation/tests exist. This does not prove full command routing, Services, scripting or current macOS menu behavior. |
| Modern collection UI | Diffable data sources and compositional collection layout | Upstream API-gap audit identifies `NSCollectionViewDiffableDataSource`, `NSDiffableDataSourceSnapshot`, `NSTableViewDiffableDataSource`, and required compositional-layout types as absent | Known source-compatibility gap for contemporary AppKit code using these APIs. |
| Dragging and file promises | Modern dragging sessions/items and promised-file provider/receiver APIs | Upstream API-gap audit identifies these families as absent | Known source-compatibility gap; legacy dragging code must be assessed separately. |
| Modern window/toolbar integration | Window tabs, tab groups and newer toolbar items | Upstream API-gap audit identifies `NSWindowTab`, `NSWindowTabGroup`, `NSSearchToolbarItem`, and `NSTrackingSeparatorToolbarItem` as absent | Known source-compatibility gap. |
| Haptics and newer input | Haptic feedback and pressure/alignment APIs | Upstream API-gap audit identifies `NSHapticFeedbackManager`, `NSPressureConfiguration`, and related APIs as absent | Known gap; these also require platform hardware/OS services. |
| Recent macOS 26 UI | Glass-effect and writing-tools API families | Upstream API-gap audit identifies `NSGlassEffectView`, `NSGlassEffectContainerView`, `NSWritingToolsCoordinator` family and related types as absent | Known current-platform gap in the audited upstream revision. |

## What the evidence does and does not establish

### Established from public source evidence

- GNUstep GUI is a substantial Objective-C GUI library based on Apple's Cocoa framework/OpenStep heritage.
- The inspected source tree contains implementations for the core classes `NSApplication`, `NSWindow`, `NSView`, `NSResponder`, `NSEvent`, `NSTextView`, and `NSMenu`.
- The inspected tree contains test areas for those classes, including specific responder-chain and first-responder tests.
- The upstream API-gap audit reports a strong OpenStep-era surface, while identifying significant modern macOS API families as absent and several declared APIs as incomplete.
- The GNUstep Windows toolchain documentation explicitly calls optional GNUstep GUI/AppKit support experimental.

### Not established

- That GNUstep's implementation is behaviorally identical to Apple's AppKit.
- That GNUstep GUI's Windows backend supports the full GUI surface in the same way as its tested Unix backends.
- That any GNUstep test suite was run by XcodeBridge during this stage.
- That GNUstep can load Apple-compiled AppKit clients or Xcode's Mach-O binaries.
- That Foundation/CoreFoundation, CoreGraphics/Quartz, WindowServer, accessibility, text services, services, scripting, security, or other Darwin integrations are compatible.
- That Xcode can launch or build a project on Windows.

## Relevance to XcodeBridge

The inventory changes the candidate assessment:

- **Classic API/source-porting path:** GNUstep has enough core class/source coverage to be worth evaluating for applications specifically designed to target GNUstep/OpenStep-compatible APIs. This is a source-porting/rebuild strategy, not a drop-in route for the unmodified Xcode binary.
- **Unmodified Xcode binary path:** this inventory does not solve Apple runtime ABI, Apple framework binary compatibility, Mach-O loader, Darwin service, graphics, text-input, security, or system integration requirements. The modern API gaps are additional blockers, but not the only blockers.
- **Windows-hosted GUI path:** Windows support for GNUstep GUI is documented as experimental by the GNUstep Windows toolchain. A Windows build/run experiment must therefore be treated as a separate feasibility test, not assumed from the presence of source files.

## Next experiments

### XB9-3a — reproducible GNUstep GUI test evidence

- Pin an exact GNUstep GUI tag/revision and matching dependencies.
- Inspect upstream CI matrix and identify which configurations actually build and run GUI tests.
- If the project can use a permitted Linux/Xvfb runner, run a bounded subset of upstream tests for NSApplication, NSWindow, NSView, NSResponder, NSEvent, NSTextView and NSMenu.
- Record exact backend, display server, runtime ABI, compiler, test names, pass/fail/skip counts and logs.
- Do not label Linux results as Windows GUI results or Apple AppKit compatibility.

### XB9-3b — Windows GUI backend feasibility

- Check the exact GNUstep Windows toolchain revision and its optional GUI build instructions.
- Determine which backend/display-server dependencies are supported on Windows and which are Unix-specific.
- Only then create a bounded Windows build/run probe. A successful compile is not a GUI runtime pass.
- Keep the documented experimental status visible.

### XB9-4 — Xcode dependency gate

- Map Xcode's actual required frameworks/services from permitted metadata and existing project evidence.
- Compare each dependency against the candidate stack; do not infer from AppKit class coverage alone.
- Do not claim Xcode feasibility until an actual authorized environment demonstrates the complete launch path.

## References

### Apple

- NSApplication: https://developer.apple.com/documentation/appkit/nsapplication
- NSWindow: https://developer.apple.com/documentation/appkit/nswindow
- NSWindow.firstResponder: https://developer.apple.com/documentation/appkit/nswindow/firstresponder
- NSResponder: https://developer.apple.com/documentation/appkit/nsresponder
- NSView: https://developer.apple.com/documentation/appkit/nsview
- Event Handling: https://developer.apple.com/documentation/appkit/event-handling

### GNUstep

- GNUstep GUI source repository: https://github.com/gnustep/libs-gui
- Upstream API gap analysis (audit date 2026-07-21; revision gui-0_32_0): https://github.com/gnustep/libs-gui/blob/master/Documentation/API-GAP-ANALYSIS.md
- GNUstep Windows MSVC toolchain (GUI/AppKit support documented as experimental): https://github.com/gnustep/tools-windows-msvc
- NSApplication implementation: https://github.com/gnustep/libs-gui/blob/master/Source/NSApplication.m
- NSWindow implementation: https://github.com/gnustep/libs-gui/blob/master/Source/NSWindow.m
- NSView implementation: https://github.com/gnustep/libs-gui/blob/master/Source/NSView.m
- NSResponder implementation: https://github.com/gnustep/libs-gui/blob/master/Source/NSResponder.m
- NSEvent implementation: https://github.com/gnustep/libs-gui/blob/master/Source/NSEvent.m
- NSTextView implementation: https://github.com/gnustep/libs-gui/blob/master/Source/NSTextView.m
- NSMenu implementation: https://github.com/gnustep/libs-gui/blob/master/Source/NSMenu.m

# XB4: AppKit window, view, and event compatibility map

## Purpose and scope

This document maps documented AppKit responsibilities to possible Windows host primitives. It is a research matrix, not an implementation and not a claim of API, behavioral, or ABI compatibility.

The immediate evidence is the Cairo visible-HWND probe in CI run `47018711456`: Cairo 1.18.6 created a surface over the `WM_PAINT` HDC of a visible top-level HWND; the test observed one paint cycle and read back three expected pixel samples. This validates one drawing path only.

## Verified AppKit model from Apple documentation

Apple documents these relationships:

- `NSApplication` maintains the application's windows.
- Each `NSWindow` maintains a hierarchy of `NSView` objects.
- The view hierarchy is used for both drawing and event handling.
- `NSWindow` places views and accepts/distributes mouse and keyboard events.
- `NSView` exposes view hierarchy, coordinate conversion, layout, drawing, and event handling.
- `NSEvent` represents input actions such as mouse clicks and key presses.

References:
- NSWindow: https://developer.apple.com/documentation/appkit/nswindow
- NSView: https://developer.apple.com/documentation/appkit/nsview
- View Hierarchy: https://developer.apple.com/documentation/appkit/view-hierarchy
- Mouse, Keyboard, and Trackpad: https://developer.apple.com/documentation/appkit/mouse-keyboard-and-trackpad
- Event Handling: https://developer.apple.com/documentation/appkit/event-handling

## Candidate mapping

| AppKit responsibility | Windows host primitive | Potentially reusable facts | Unproven or incompatible semantics |
|---|---|---|---|
| NSApplication window registry and event coordination | Application-owned HWND registry plus Win32 message queue | Track windows and retrieve/dispatch native messages | AppKit run-loop modes, activation, menu/key-equivalent routing, and responder dispatch |
| NSWindow lifecycle and presentation | Top-level HWND; messages including WM_SIZE, WM_MOVE, WM_SHOWWINDOW, WM_CLOSE, WM_PAINT, WM_SETFOCUS, WM_KILLFOCUS | Show/hide, geometry, close request, focus transitions, paint notification | NSWindow style masks, key/main distinction, levels, restoration, delegates, screen/window-server semantics |
| NSView hierarchy | Application-owned logical tree of view nodes; child HWND only where a native child control is actually required | Parent-child structure, rectangles, explicit hit testing | NSView is not equivalent to one HWND per view; coordinate conventions, flipped views, clipping, layout, responder chain, layers/backing |
| NSEvent input | Win32 mouse, keyboard, character, and focus messages | Raw host input facts can be normalized into internal records | Text input and IME, key interpretation, modifier semantics, event ordering/coalescing, gestures, tablet/pressure, touch |
| Responder and first-responder behavior | Explicit focus state and logical dispatch chain | A shim can model a focused node and ancestor traversal | HWND focus is not NSResponder; key-view loop, action forwarding, key equivalents, and command validation |
| View drawing and invalidation | WM_PAINT, invalidation regions, Cairo/GDI | The current probe confirms a narrow Cairo paint-DC operation | Nested clipping, dirty-region propagation, backing stores, high-DPI, Core Animation, Quartz behavior |

The Windows entries are candidate primitives only. Similar names or overlapping responsibilities do not establish matching behavior.

## Known evidence

### Cairo visible-HWND test

- PR workflow run: `47018711456` — success.
- Push workflow run: `47018709161` — success.
- Job: `Cairo visible HWND presentation` — success.
- Log marker: `CAIRO_WIN32_HWND_PROBE_OK`.
- Log values: `CAIRO_VERSION=1.18.6`, `HWND_VISIBLE=true`, `WM_PAINT_COUNT=1`.
- Pixel samples: solid fill, translated fill, and stroked path all matched expected COLORREF values.
- Artifact: https://github.com/shton13275-2/XcodeBridge/actions/runs/47018711456/artifacts/15677658654

### What this does not prove

- It does not test actual user interaction with the CI window.
- It does not test DWM composition, multi-monitor behavior, DPI scaling, accessibility, IME, or input dispatch.
- It does not implement NSWindow, NSView, NSEvent, NSResponder, or NSApplication.
- It does not establish CoreGraphics API/ABI compatibility.
- It does not launch Xcode or execute Apple-built binaries.

## Next controlled experiments

### XB4-W1: HWND lifecycle observation

**Implemented and validated in Windows CI run `47021488317`.**

- Probe source: `tests/xb4/appkit_hwnd_lifecycle_probe.c`.
- Workflow job: `Win32 two-window lifecycle observation`.
- Creates two independent top-level HWNDs on one thread.
- Observes `WM_CREATE`, `WM_SHOWWINDOW`, `WM_MOVE`, `WM_SIZE`, `WM_SETFOCUS`, `WM_KILLFOCUS`, `WM_PAINT`, `WM_CLOSE`, and `WM_DESTROY`.
- Exercises show/hide, move/resize, focus transfer in both directions, explicit invalidation/paint, and close/destruction.
- Checks that each window's observed create/show/paint/close/destroy sequence is ordered and that both windows end destroyed.
- Emits `XB4_HWND_LIFECYCLE_PROBE_OK` only when all assertions pass.

The test uses synchronous Win32 operations and an explicit `WM_CLOSE` message; it does not simulate a user's click on a title-bar close button or run a full interactive desktop event loop. It is evidence about Win32 HWND lifecycle primitives only, not NSWindow behavior or AppKit parity.

### XB4-W2: logical view tree

**Implemented and validated in Windows CI run `47022303454`; the dedicated job passed.**

- Probe source: `tests/xb4/appkit_logical_view_tree_probe.c`.
- Workflow job: `Host-independent logical view tree`.
- Uses a host-independent C model: one root node with nested rectangular logical nodes; it creates no HWNDs and has no AppKit dependency.
- Checks parent/child attachment, duplicate-parent rejection, cycle rejection, and child removal.
- Checks nested local-to-window and window-to-local coordinate conversion.
- Checks hit testing with overlapping siblings; the last-added sibling is treated as frontmost.
- Checks parent-bounds clipping so a child extending outside its parent is not hit outside the parent's bounds.
- Checks dirty-rectangle clipping, coordinate translation, propagation to ancestors, and union of repeated invalidations.
- Emits `XB4_LOGICAL_VIEW_TREE_PROBE_OK` only when all assertions pass.

This is a deliberately small compatibility-model experiment. It does not implement NSView, Auto Layout, flipped coordinate systems, CALayer/backing stores, drawing, accessibility, or the AppKit responder chain. Its coordinate and z-order rules are explicit test-model choices, not a claim that all AppKit semantics have been reproduced.

### XB4-W3: input normalization

**Implemented and validated in PR CI run `47023565652` and push CI run `47023541250`; both workflow runs passed.**

- Probe source: `tests/xb4/appkit_input_normalization_probe.c`.
- Workflow job: `Win32 input normalization`.
- Creates a hidden test HWND and sends a deterministic sequence of Win32 messages directly through its window procedure; it does not depend on physical keyboard/mouse input or a visible desktop.
- Normalizes mouse move and left-button transitions with signed client coordinates and the Shift/Control state supplied by the mouse message.
- Normalizes key down/up with virtual-key value, scan code, repeat count, extended-key bit, previous-state bit, and transition bit.
- Tracks Shift, Control, and Alt modifier state from the corresponding key messages. This is a small project-owned state model, not a complete Windows keyboard-state implementation.
- Represents `WM_CHAR` / `WM_SYSCHAR` as individual UTF-16 code units, not Unicode scalar values or complete text-input sessions.
- Records focus gain/loss and preserves event order in a bounded event log.
- Emits `XB4_INPUT_NORMALIZATION_PROBE_OK` only when all deterministic assertions pass.
- Validation: both PR run `47023565652` and push run `47023541250` passed, including the dedicated input-normalization job.

The probe does not implement NSEvent, AppKit event coalescing, text services, IME, dead-key composition, Unicode text-session handling, gestures, tablet/pressure, touch, accessibility, or NSResponder dispatch. Direct `SendMessageW` calls validate the normalization function against known message fields; they do not prove real hardware input delivery or full message-loop behavior.

### Exit criteria

A stage passes only when its own tests and logs pass. Keep three classifications separate:
1. Host primitive available.
2. Project-owned compatibility model implemented and tested.
3. Apple API/behavior/ABI compatibility demonstrated.

The current evidence reaches only classification 1 for a narrow drawing path. No AppKit compatibility claim is justified yet.

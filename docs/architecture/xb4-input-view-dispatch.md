# XB4-W4: Input-to-view dispatch model

## Purpose

Connect the isolated input-normalization and logical-view-tree experiments with a small, host-independent dispatch model. This is a project-owned model for controlled testing, not an AppKit implementation.

## Model contract

- Pointer events are hit-tested against the logical view tree. Hidden nodes are ignored, parent bounds clip descendants, and the last-added overlapping sibling is treated as frontmost (the explicit W2 model rule).
- Pointer delivery begins at the deepest hit node and walks toward the root. Only nodes marked as pointer handlers receive the event.
- Pointer coordinates are converted from window coordinates into each recipient's local coordinates before delivery.
- Key and text-code-unit events begin at the explicitly focused view and walk toward the root. Only nodes marked as keyboard handlers receive them.
- Focus can be assigned only to a visible node attached to the supplied root. A focus change emits focus-lost for the old node and focus-gained for the new node when those nodes opt into focus notifications.
- Reassigning focus to the same node does not emit duplicate notifications.
- Detached or hidden nodes cannot be focused. The model does not own memory or mutate the view hierarchy.

## Validation

Probe source: tests/xb4/appkit_input_view_dispatch_probe.c.

Workflow: .github/workflows/xb4-input-view-dispatch.yml.

The Windows CI job compiles the portable C probe with MSVC /W4 /WX /std:c11, runs deterministic assertions, and requires the marker XB4_INPUT_VIEW_DISPATCH_PROBE_OK. The dedicated workflow (run 47025072839), Python suite (run 47025073008), Mach-O LLVM cross-check (run 47025072919), and full XB4 Windows API workflow (run 47025072945) all passed on PR head c95f65685d2bf2648be317a79f30df3bc712c66e.

## Explicit limitations

The probe receives already-normalized project-owned event records. It does not call Win32 APIs, capture physical input, or test the Windows message loop. Its bubbling and focus rules are explicit model choices, not asserted to match NSResponder, NSEvent, NSView, AppKit tracking areas, key-view loops, action routing, event coalescing, or accessibility behavior. IME, dead-key composition, text services, gestures, touch, tablet input, drag-and-drop, and multi-window dispatch are out of scope.

Passing this probe demonstrates only that this isolated routing model behaves as specified by its tests. It does not demonstrate AppKit compatibility, Apple ABI compatibility, or the ability to launch Xcode.

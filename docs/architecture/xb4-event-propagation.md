# XB4-W5: Event handling outcomes and propagation control

## Purpose

Extend the W4 input-to-view dispatch model with explicit handler outcomes. The model distinguishes a handler that passes an event, handles it while allowing ancestor delivery, or handles it and stops further propagation.

This is a project-owned routing model. The decision values are explicit test semantics and are not claimed to reproduce AppKit behavior.

## Model contract

- Pointer events are hit-tested using the W4-style logical view hierarchy.
- Keyboard and text events start at the supplied focused view, provided it belongs to the supplied root hierarchy.
- Each view has independent pointer and keyboard handler decisions.
- HANDLER_PASS records no delivery and continues to the parent.
- HANDLER_HANDLE_CONTINUE records delivery, marks the event handled, and continues to the parent.
- HANDLER_HANDLE_STOP records delivery, marks the event handled, and stops ancestor traversal.
- Dispatch results report the hit target, ordered deliveries, whether any handler handled the event, whether propagation stopped, and whether the bounded delivery buffer overflowed.
- A hidden child is excluded from pointer hit testing.

## Validation

Probe: tests/xb4/appkit_event_propagation_probe.c.

Workflow: .github/workflows/xb4-event-propagation.yml.

The Windows CI job compiles with MSVC /W4 /WX /std:c11, runs deterministic assertions, and requires XB4_EVENT_PROPAGATION_PROBE_OK. The dedicated workflow passed on the current PR head in run 47026184972; compilation, execution, and artifact upload all succeeded.

## Explicit limitations

This model does not capture physical input, run a Win32 message loop, implement NSEvent, NSResponder, NSView, or AppKit action routing, and does not establish AppKit behavioral or ABI compatibility. Handler decisions are test-controlled outcomes, not callbacks into application code. It does not implement event monitors, tracking areas, gesture recognizers, key equivalents, command validation, IME, text services, drag-and-drop, accessibility, or multi-window routing.

A passing test proves only that this isolated project-owned model follows the documented rules. It does not prove Xcode can launch or run on Windows.

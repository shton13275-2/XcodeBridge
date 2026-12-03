# XB4-W7: Explicit focus traversal order

## Purpose

Test deterministic forward and reverse movement through a caller-supplied focus order. This is a project-owned policy model, not an implementation of AppKit key-view loops or Tab-key behavior.

## Model contract

- The caller supplies an ordered list of candidate views; the model does not infer order from hierarchy layout.
- Forward and reverse traversal wrap at the ends of the supplied list.
- Hidden views, detached views, and views marked non-focusable are skipped.
- If no eligible candidate exists, focus is cleared.
- An empty order safely clears focus.
- Focus changes update project-owned gained/lost counters.
- The order is bounded to the fixed probe capacity.

## Validation

Probe: `tests/xb4/appkit_focus_traversal_probe.c`.

Workflow: `.github/workflows/xb4-focus-traversal.yml`.

The Windows job compiles with MSVC `/W4 /WX /std:c11`, executes deterministic assertions, and requires `XB4_FOCUS_TRAVERSAL_PROBE_OK`.

## Explicit limitations

This does not implement NSView key-view loops, nextKeyView, default focus behavior, Tab/Shift-Tab keyboard event processing, accessibility focus order, window key status, modal focus, or platform focus restoration. It only validates the explicit order supplied by the caller. It does not establish AppKit compatibility, Apple ABI compatibility, or Xcode launch capability.

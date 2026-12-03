# XB4-W6: Focus lifecycle and invalidation

## Purpose

Define deterministic focus ownership rules for the project-owned logical view model when views become hidden or detached. This is a separate host-independent probe; it does not claim to reproduce AppKit focus behavior.

## Model contract

- Focus may be assigned only to a view attached to the configured root and with no hidden ancestor.
- Assigning focus to the current focused view is idempotent and emits no duplicate transition.
- Changing focus records one loss for the old view and one gain for the new view.
- Hiding a view clears focus if the focused view is that node or one of its descendants.
- A hidden view or descendant cannot be focused.
- Detaching a subtree clears focus if the focused view is inside that subtree.
- Clearing an already-empty focus state is idempotent.
- The model records transition counts; it does not own view memory or dispatch platform events.

## Validation

Probe: `tests/xb4/appkit_focus_lifecycle_probe.c`.

Workflow: `.github/workflows/xb4-focus-lifecycle.yml`.

The Windows job compiles with MSVC `/W4 /WX /std:c11`, executes deterministic assertions, and requires `XB4_FOCUS_LIFECYCLE_PROBE_OK`.

## Explicit limitations

This model is project-defined. It does not implement NSWindow key/main-window rules, NSResponder, key-view loops, AppKit notifications, accessibility focus, focus restoration policy, modal sessions, or actual keyboard input. The probe establishes only the documented behavior of this isolated model, not AppKit compatibility or Xcode launch capability.

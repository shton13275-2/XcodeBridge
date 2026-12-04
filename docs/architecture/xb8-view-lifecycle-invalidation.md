# XB8-6: View visibility, attachment, movement, and invalidation

## Purpose

Test a bounded lifecycle for the project-owned logical view tree on the Win32/Cairo host:

- A visible, attached child participates in drawing and hit testing.
- Hiding the child and repainting its old bounds restores the parent's pixels and excludes the child from hit testing.
- Showing the child and repainting restores both drawing and hit testing.
- Detaching the child removes it from traversal, drawing, and hit testing.
- Reattaching the same child at a new parent-local frame, followed by invalidating the union of old and new bounds, clears the old location and paints the new location.
- Hit testing follows the moved child and no longer selects it at its previous location.
- A sentinel outside the invalidated regions remains unchanged.

## Probe

Source: `tests/xb8/view_lifecycle_invalidation_probe.c`.

The test uses one root, one parent, and one child. The child is hidden, shown, detached, and reattached at a different frame. Pixel readback and deterministic tree hit tests check each state transition. The invalidation regions are explicitly supplied by the probe; the probe does not implement automatic damage-region calculation or a production view ownership system.

The workflow compiles with GCC C11, `-Wall -Wextra -Werror`, Cairo Win32 surface support, and Win32 system libraries. Required marker: `XB8_VIEW_LIFECYCLE_INVALIDATION_OK`.

## Scope and limitations

This validates only the simple project-owned tree representation and explicit Win32 invalidation rectangles. It does not implement reference counting, observer notifications, animations, asynchronous destruction, automatic layout, accessibility lifecycle, or concurrent mutation. It does not establish AppKit/NSView/Core Animation/CoreGraphics or Xcode compatibility. No Apple SDK or Apple developer tool is downloaded, installed, or used.

## Validation

Pending CI execution for this change. No pass is claimed until the Windows/Cairo job, companion workflows, logs, and artifact are inspected.

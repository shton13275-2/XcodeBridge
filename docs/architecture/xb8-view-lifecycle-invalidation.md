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

Windows/Cairo workflow [#47283170593](https://github.com/actions/runs/47283170593) completed successfully on commit `cdd32bcb788e605f24e3091e5e7fe2f50ada8ca4`.

Observed results:

- `XB8_VIEW_LIFECYCLE_INVALIDATION_OK` emitted.
- Visible child pixel: `0x2850C8`; hidden and detached child positions returned to parent pixel `0x50463C`.
- After movement, old position read `0x50463C` and new position read `0x2850C8`.
- Hit testing followed hide/show, detach/reattach, and movement transitions.
- Outside-update sentinel remained `0x030201`.
- Existing two-window, logical-tree/layout/partial-redraw, and z-order/parent-clipping probes also passed in the same job.
- Evidence artifact: [xb8-integrated-win32-cairo-host-ui](https://github.com/actions/runs/47283170593/artifacts/15816414469), artifact ID `15816414469`, 64,712 bytes, expires 2026-12-18.

The workflow job completed with success. This result applies to this exact commit and the Windows 2025 runner; it does not establish native Apple framework compatibility.

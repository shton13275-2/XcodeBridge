# XB8-2: Logical view tree integrated with the Win32/Cairo host

## Purpose

XB8-2 connects the project-owned logical view tree, pointer/key event routing, focus policy, and dirty-state invalidation to an actual Win32 host window and Cairo paint path. The implementation is intentionally a bounded compatibility-model experiment; it does not implement AppKit or claim semantic equivalence.

## Integrated probe

Source: `tests/xb8/logical_view_tree_host_integration_probe.c`.

The probe creates one visible Win32 host window and attaches a logical tree:

- root window node
- nested panel
- two visible focusable button nodes
- one hidden focusable node used to verify traversal filtering

The same tree drives both drawing and input:

- `WM_PAINT` traverses the tree and paints each node with Cairo using nested local coordinates and clipping.
- Pixel readback checks the rendered leaf, panel, and root regions.
- `WM_LBUTTONDOWN` is converted into a logical hit test. The target receives the pointer event, followed by ancestor bubbling.
- A pointer hit assigns logical focus to a focusable target.
- `WM_KEYDOWN/VK_TAB` advances through an explicitly supplied focus order and skips the hidden node.
- `WM_KEYDOWN/VK_SPACE` dispatches a keyboard event from the focused node through its ancestors.
- A child dirty rectangle is translated and clipped while propagating through its ancestors. The host is invalidated and repainted, after which the model dirty flags are cleared.

The workflow compiles with GCC C11, `-Wall -Wextra -Werror`, Cairo Win32 surface support, and Win32 system libraries. It requires the success marker `XB8_LOGICAL_VIEW_TREE_HOST_OK` and uploads both probe logs.

## Validation boundaries

This validates only the project's own small tree/event/focus policy operating inside the tested Windows runner. Pointer and keyboard messages are injected with `SendMessageW`; this is not physical input. Focus traversal order is supplied explicitly rather than inferred from native accessibility or AppKit rules. Cairo drawing is not CoreGraphics or Quartz. The probe does not test AppKit, NSView, NSResponder, NSWindow, Auto Layout, Core Animation, accessibility, IME, DPI scaling, or Xcode.

## Pass criteria

1. The logical hierarchy attaches successfully.
2. Cairo paints the tree and the three selected pixel samples match.
3. A host mouse message hits the intended leaf and bubbles in leaf-to-root order.
4. Logical focus is assigned, Tab skips a hidden view, and focus gain/loss counters update.
5. A keyboard event bubbles from the focused leaf through its ancestors.
6. Dirty state propagates to the root and is consumed by the host repaint.
7. The host window closes and the executable emits the required marker.

No Apple SDK, Xcode, or Apple developer tool is downloaded, installed, or used.


## CI result — run #47267104915 (2026-12-04)

Run: https://github.com/actions/runs/47267104915

The dedicated Windows job completed successfully with Cairo 1.18.6. Both required markers were present:

- `XB8_HOST_UI_INTEGRATION_OK`
- `XB8_LOGICAL_VIEW_TREE_HOST_OK`

The logical-tree log recorded successful pixel readback for the button, panel, and root; pointer hit testing and leaf-to-root bubbling; logical focus assignment; Tab traversal skipping the hidden node; keyboard bubbling; dirty-state propagation; repaint consumption; and host-window teardown.

The evidence logs were uploaded in artifact [`xb8-integrated-win32-cairo-host-ui`](https://github.com/actions/runs/47267104915/artifacts/15809737446).

This result is limited to the tested Windows runner and the project-owned model. It is not evidence of AppKit or Xcode compatibility.


## XB8-3: resize-driven layout

The same probe now exercises the host resize path:

- `WM_SIZE` updates the root view to the current client dimensions.
- The panel remains inset by 20 logical pixels on each edge.
- The first button remains anchored at the panel's upper-left inset.
- The second button is anchored 50 logical pixels from the panel's trailing edge.
- The hidden focus-test node remains 35 logical pixels from the panel's bottom edge.
- Both an enlarged and a reduced client size are applied with `SetWindowPos`; the test checks the resulting client dimensions and recomputed view frames.
- Cairo pixel readback verifies the trailing button at its new position after both resize operations.
- The root-background sample is taken at client coordinate `(5, 5)`, outside the panel's 20-pixel inset; the panel covers the interior point `(160, 120)` and therefore cannot serve as a root-color sample.

The test rejects client sizes below the minimum dimensions required by this deliberately simple layout policy. This is a fixed-margin/fixed-size demonstration, not a general constraint solver or Auto Layout implementation.

## Validation boundary

The test uses programmatic Win32 window resizing and verifies `WM_SIZE` handling, project-owned frame calculations, and Cairo redraw on the current Windows runner. It does not test interactive dragging with a physical pointer, per-monitor DPI changes, display scaling, native accessibility layout, or AppKit/Auto Layout behavior.


## XB8-3 CI result — run #47274496429 (2026-12-04)

Run: https://github.com/actions/runs/47274496429

The dedicated Windows job completed successfully. GCC C11 compilation with `-Wall -Wextra -Werror` passed for both host probes. The log emitted:

- `XB8_HOST_UI_INTEGRATION_OK`
- `XB8_LOGICAL_VIEW_TREE_HOST_OK`

The resize probe confirmed the initial layout, enlarged and reduced client dimensions, updated root and nested frames, and Cairo pixel readback after both resize operations. The root sample at `(5, 5)` returned `0x3C2814`, outside the panel inset; the panel sample returned `0x64503C`. The trailing button pixel was verified at both resized positions.

Evidence artifact: [`xb8-integrated-win32-cairo-host-ui`](https://github.com/actions/runs/47274496429/artifacts/15812098351).

This validates only the project-owned fixed-margin layout on the tested Windows runner. It is not evidence of Auto Layout, AppKit, or Xcode compatibility.


## XB8-4: partial redraw and update-region clipping

The logical-tree host probe now checks a bounded partial repaint:

- `WM_PAINT` records `PAINTSTRUCT.rcPaint` and verifies that the rectangle is non-empty and contained by the current client area.
- Cairo receives an explicit clip matching the Win32 update rectangle before the logical tree is traversed.
- The probe writes a sentinel pixel outside the requested update region, invalidates a small rectangle over the trailing button, and calls `UpdateWindow`.
- It verifies that the reported paint rectangle matches the requested rectangle, that the sentinel outside the region is unchanged, and that a pixel inside the requested region is repainted with the button color.
- The existing full-window resize, input, focus, dirty propagation, and teardown checks remain in the same executable.

This is a deterministic update-region test on the Win32/Cairo host. It does not establish a general retained-mode compositor, occlusion handling, arbitrary overlapping damage-region scheduling, or AppKit/CoreGraphics equivalence.


## XB8-4 CI result — run #47276250071 (2026-12-04)

Run: https://github.com/actions/runs/47276250071

All five workflows associated with the PR head commit `271dbef8cc11e16ee0d5b6f762f6908cab67e56d` completed successfully. The dedicated Windows/Cairo job compiled both host probes with GCC C11 and `-Wall -Wextra -Werror`, then emitted both required markers:

- `XB8_HOST_UI_INTEGRATION_OK`
- `XB8_LOGICAL_VIEW_TREE_HOST_OK`

The partial-update assertions passed:

- Win32 reported the bounded update rectangle requested by the probe.
- The pixel outside the update region remained `0x030201`.
- The pixel inside the updated button region was repainted as `0x50A028`.
- The pre-existing resize, pointer routing, focus, keyboard dispatch, dirty propagation, and teardown assertions also passed.

Evidence artifact: [`xb8-integrated-win32-cairo-host-ui`](https://github.com/actions/runs/47276250071/artifacts/15813047703) (expires 2026-12-18).

This is evidence only for the tested Win32/Cairo update-region path. It does not demonstrate a general compositor, occlusion handling, arbitrary damage-region scheduling, AppKit/CoreGraphics compatibility, or Xcode compatibility.

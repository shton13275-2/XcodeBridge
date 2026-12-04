# XB8-5: Sibling z-order and parent-child clipping

## Purpose

Verify three explicit rules in the project-owned logical view model on the Win32/Cairo host:

1. Child order is back-to-front for painting, so a later sibling paints above an earlier sibling.
2. Hit testing walks siblings in reverse paint order, selecting the topmost overlapping sibling.
3. A parent's Cairo clip constrains all descendants, including a child whose frame extends beyond the parent.

## Probe

Source: `tests/xb8/z_order_parent_clipping_probe.c`.

The deterministic tree contains a root, an inset parent, two overlapping siblings, and a third child that extends past the parent's right edge. Pixel readback checks the back-only area, the overlapping topmost area, the overflowing child's visible area inside the parent, and the root area immediately outside the parent. Hit-test checks verify topmost selection and rejection of the overflowing child outside the parent.

A small update rectangle is then invalidated over the overlap. The probe checks that Win32 reports the requested bounded update rectangle, that a sentinel outside the update remains unchanged, and that the topmost sibling is still visible after partial redraw.

The workflow compiles with GCC C11, `-Wall -Wextra -Werror`, Cairo Win32 surface support, and Win32 system libraries. Required marker: `XB8_Z_ORDER_PARENT_CLIP_OK`.

## Scope and limitations

This is a bounded test of the project's own child-array ordering, reverse hit testing, nested Cairo clips, and Win32 update-region clipping. It does not implement a general compositor, translucent blending, arbitrary occlusion invalidation, or native accessibility ordering. It is not evidence of AppKit, Core Animation, CoreGraphics, or Xcode compatibility. No Apple SDK or Apple developer tool is downloaded, installed, or used.

## Validation

Windows/Cairo workflow runs [#47280423986](https://github.com/actions/runs/47280423986) and [#47280440131](https://github.com/actions/runs/47280440131) completed successfully. Both compiled with GCC C11 and `-Wall -Wextra -Werror`, ran the original two-window and logical-tree probes, ran this z-order probe, and uploaded the evidence artifact.

Observed values in the z-order log:

- `BACK_ONLY_PIXEL=0x283CC8`
- `OVERFLOW_INSIDE_PARENT_PIXEL=0x28B4DC`
- `OVERFLOW_CLIPPED_OUTSIDE_PARENT_PIXEL=0x282018`
- `OVERLAP_TOPMOST_PIXEL=0xDC5028`
- `Z_ORDER_OUTSIDE_UPDATE_SENTINEL=0x030201`
- `Z_ORDER_PARTIAL_REDRAW_TOPMOST_PIXEL=0xDC5028`
- Required marker: `XB8_Z_ORDER_PARENT_CLIP_OK`

Both runs report all steps successful, including compilation, probe execution, and artifact upload. The artifact from run #47280423986 is [xb8-integrated-win32-cairo-host-ui](https://github.com/actions/runs/47280423986/artifacts/15814979845); run #47280440131 uploaded the same artifact name at [artifact 15816225001](https://github.com/actions/runs/47280440131/artifacts/15816225001). Artifacts expire on 2026-12-18.

These results validate only the tested Win32/Cairo model and CI environment; they do not establish AppKit, Core Animation, CoreGraphics, or Xcode compatibility.

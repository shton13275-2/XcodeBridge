# XB8-1: Integrated Win32 and Cairo host UI probe

## Purpose

XB4 validated selected Windows host primitives independently: top-level HWND lifecycle, a host-independent logical view model, input normalization, focus/event models, and Cairo drawing through a visible HWND paint DC. XB8-1 joins a small subset of those primitives in one executable so the project can observe whether they cooperate in a single host process.

This is a Windows host integration experiment only. It is not an AppKit implementation and does not load Apple frameworks.

## Integrated behavior

`tests/xb8/integrated_win32_cairo_host_probe.c` creates two independent top-level Win32 windows. For each window it:

- Records creation, paint, focus, mouse-down, close, and destroy events.
- Creates a Cairo Win32 surface over the `WM_PAINT` HDC.
- Draws a window-specific background and a differently colored logical child rectangle.
- Reads back pixels from the visible HWND client area using `GetPixel`.
- Routes deterministic `WM_LBUTTONDOWN` messages through a small logical rectangle hit test.
- Transfers focus between the two windows and checks focus gain/loss observations.
- Closes and destroys both windows and validates the final lifecycle state.

The Windows workflow uses the MSYS2 UCRT64 Cairo package and requires its Win32 surface feature macro. It records the Cairo version and uploads the executable's log.

## Validation criteria

The executable emits `XB8_HOST_UI_INTEGRATION_OK` only if:

1. Both HWNDs are created and visible.
2. Cairo successfully paints both windows.
3. The four expected client-area pixel samples match the per-window background and child colors.
4. Focus moves from the first window to the second and the first window observes focus loss.
5. Deterministic mouse messages are delivered to the intended window and the logical child hit test accepts only the in-bounds point.
6. Both windows receive close and destroy notifications and no longer exist.

The CI workflow must pass compilation, execution, and the explicit success-marker check. A green job alone is not enough if the marker is absent.

## Important limits

- Mouse input is delivered by deterministic `SendMessageW`; this is not a physical mouse or interactive desktop test.
- The logical child is a small rectangle in this probe, not the full XB4 logical view tree or NSView.
- Focus is Win32 thread/window focus, not NSResponder or AppKit first-responder behavior.
- Cairo is a host drawing backend, not CoreGraphics or Quartz 2D.
- The probe does not test accessibility, IME/text input, menus, drag-and-drop, high-DPI behavior, DWM composition, multiple monitors, Core Animation, or AppKit APIs.
- It does not launch Xcode or execute Apple-built binaries.

## Next experiments

After the integrated host path passes, extend it in separate steps: connect the existing project-owned logical view tree to hit testing and invalidation; add explicit event propagation and focus traversal; then test resizing and repaint ordering. Keep each host primitive and project-defined policy separate from any claim of AppKit equivalence.


## CI result — run #47262935206 (2026-12-04)

Run: https://github.com/actions/runs/47262935206

The dedicated Windows integration job completed successfully. The runner used Cairo 1.18.6 with `CAIRO_HAS_WIN32_SURFACE=1`. The log confirms:

- Both top-level HWNDs were created and visible.
- Cairo completed `WM_PAINT` on both windows.
- All four client-area pixel readbacks matched the expected window-specific background and logical-child colors.
- Focus moved from the first window to the second; the first window observed focus loss.
- The deterministic mouse messages reached the intended window and only the in-bounds logical-child point was accepted.
- Both windows closed and were destroyed.
- The executable emitted `XB8_HOST_UI_INTEGRATION_OK`.

The same PR-head Python workflow [#47262948603](https://github.com/actions/runs/47262948603) completed all 11 jobs successfully and ran 128 tests (`OK`). Other independent project workflows triggered on the same commit are tracked separately.

### Conclusion

This is the first combined host-side observation in this stage: two visible Win32 windows, Cairo drawing through each window's paint DC, deterministic logical hit testing, focus transfer, and window teardown all worked together in the tested GitHub Windows runner.

It remains evidence only for this small Win32/Cairo host prototype. It does not establish AppKit, NSView, NSResponder, CoreGraphics, interactive physical input, or Xcode compatibility.

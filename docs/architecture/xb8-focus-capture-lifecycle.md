# XB8-7: Focus and pointer-capture lifecycle

## Purpose

Test that host-held input references cannot outlive the visible, attached state of their target:

- A visible attached focusable view can receive focus and keyboard input.
- A visible attached view can receive pointer capture and captured-pointer input.
- Hiding an ancestor clears focus and pointer capture held by any descendant.
- Hiding the target itself clears its own focus and pointer capture.
- Detaching a target or an ancestor clears host references into the detached subtree.
- Hidden or detached views cannot reacquire focus or pointer capture.
- Reattaching a view or ancestor restores tree membership only; stale focus/capture is not silently restored.

## Probe

Source: `tests/xb8/focus_capture_lifecycle_probe.c`.

The standalone C probe uses a root/panel/button tree and a host state containing a focused-view pointer and pointer-capture pointer. It validates state transitions and verifies that keyboard/captured-pointer dispatch does not reach hidden or detached nodes. The probe is compiled with GCC C11 and `-Wall -Wextra -Werror` in the Windows CI workflow.

Required marker: `XB8_FOCUS_CAPTURE_LIFECYCLE_OK`.

## Validation

Windows/Cairo workflow [#47335805840](https://github.com/actions/runs/47335805840) completed successfully on commit `552ced4326309d972385e700cbfef82e737ee577`.

The job completed all steps successfully, including the new standalone focus/capture probe. Its log confirms:

- Attached visible target accepts focus and pointer capture.
- Focused/captured target receives input.
- Hiding an ancestor clears descendant focus and pointer capture.
- Hidden subtrees receive no stale keyboard or captured-pointer input and cannot reacquire either reference.
- Showing the ancestor permits explicit reacquisition.
- Hiding the target clears its own references.
- Detaching a child or ancestor clears host references into the detached subtree.
- Detached nodes receive no stale input.
- Reattachment restores tree membership only; it does not silently restore stale focus or capture.

Required marker observed: `XB8_FOCUS_CAPTURE_LIFECYCLE_OK`.

The same Windows/Cairo job also reran and passed the existing two-window host, logical view tree/layout/partial redraw, z-order/parent clipping, and view lifecycle invalidation probes. It emitted:

- `XB8_HOST_UI_INTEGRATION_OK`
- `XB8_LOGICAL_VIEW_TREE_HOST_OK`
- `XB8_Z_ORDER_PARENT_CLIP_OK`
- `XB8_VIEW_LIFECYCLE_INVALIDATION_OK`
- `XB8_FOCUS_CAPTURE_LIFECYCLE_OK`

The four companion workflows completed successfully on the same commit:

- Darling WSL2 probe: [#47335805805](https://github.com/actions/runs/47335805805)
- Windows API probes: [#47335805878](https://github.com/actions/runs/47335805878)
- Python tests: [#47335805817](https://github.com/actions/runs/47335805817)
- Darwin Mach-O native loader boundary: [#47335805873](https://github.com/actions/runs/47335805873)

Evidence artifact: [xb8-integrated-win32-cairo-host-ui](https://github.com/actions/runs/47335805840/artifacts/15842365336). Size: 76,645 bytes. Retention expiry: 2026-12-18. SHA-256: `3fd869e506398fce0cb878d19fa29143ffd733e37fabccf2a717f0fb902ba2f1`.

## Scope and limitations

This is a small project-owned state model. It does not implement the Windows OS pointer-capture APIs, actual keyboard focus messages, pointer cancellation events, event queues, reference counting, asynchronous destruction, or thread safety. It does not establish AppKit/NSView responder-chain semantics, Core Animation/CoreGraphics, or Xcode compatibility. No Apple SDK or Apple developer tool is downloaded, installed, or used.

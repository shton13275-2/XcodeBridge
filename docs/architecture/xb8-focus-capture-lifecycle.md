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

## Scope and limitations

This is a small project-owned state model. It does not implement the Windows OS pointer-capture APIs, actual keyboard focus messages, pointer cancellation events, event queues, reference counting, asynchronous destruction, or thread safety. It does not establish AppKit/NSView responder-chain semantics, Core Animation/CoreGraphics, or Xcode compatibility. No Apple SDK or Apple developer tool is downloaded, installed, or used.

## Validation

Pending CI execution. No pass is claimed until the Windows workflow, logs, and evidence artifact are inspected.

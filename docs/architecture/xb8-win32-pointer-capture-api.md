# XB8-8: Native Win32 pointer-capture API lifecycle

## Purpose

Validate the operating system's Win32 mouse-capture ownership independently from the project-owned logical capture model in XB8-7.

## Probe

Source: `tests/xb8/win32_pointer_capture_api_probe.c`.

The probe creates two real HWND top-level windows on one thread and exercises:

- `SetCapture` to assign capture to the first window.
- `SetCapture` on the second window to transfer ownership.
- The previous owner receiving `WM_CAPTURECHANGED` with the new owner HWND.
- `ReleaseCapture` clearing ownership and notifying the previous owner with a NULL new-owner HWND.
- A `WM_CANCELMODE` handler releasing capture when its own HWND owns it. The test sends this message directly, so this validates the handler path, not an OS-generated cancellation scenario.
- Destruction of a window while it owns capture, followed by verification that `GetCapture` reports no remaining capture owner.

The probe compiles as C11 with `-Wall -Wextra -Werror` on the Windows runner and links only `user32`. It does not require Cairo or Apple SDKs.

Required marker: `XB8_WIN32_POINTER_CAPTURE_API_OK`.

## Validation

Pending Windows CI execution. Do not treat compilation or the existence of this document as evidence of a passing runtime test.

## Scope and limitations

This is a native Win32 API probe running on a GitHub-hosted Windows runner. It does not implement AppKit event dispatch, NSView tracking areas, macOS pointer semantics, or Xcode compatibility. The `WM_CANCELMODE` test uses a direct `SendMessageW` call to exercise the host's cancellation handler; it does not claim to reproduce every system-generated cancellation condition. No Apple SDK or Apple developer tool is downloaded, installed, or used.

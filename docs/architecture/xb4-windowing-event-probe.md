# XB4: Win32 window message dispatch probe

## Status

- Stage: implemented; awaiting Windows CI.
- Source: `tests/xb4/win32_window_message_probe.c`
- Workflow job: `win32-window-message-loop`
- Result classification: native Win32 message-dispatch smoke test, not AppKit compatibility.

## Purpose

The Cairo HWND probe established that a visible Win32 window can receive a paint cycle and that Cairo can draw through its paint HDC. The next boundary is the window procedure and message queue: can a small native Windows window receive, dispatch, and process a controlled set of window messages?

This probe creates and shows a top-level HWND, posts a bounded set of test messages, dispatches them through a non-blocking message pump, and checks the values observed by its window procedure.

## Tested messages

| Message | How it is produced | Assertion |
|---|---|---|
| `WM_SIZE` | Explicit `PostMessageW` | Restored size payload is 320 x 240 |
| `WM_KEYDOWN` | Explicit `PostMessageW` | Virtual key is `VK_F6` |
| `WM_MOUSEMOVE` | Explicit `PostMessageW` | Client coordinates are 37, 29 |
| `WM_CLOSE` | Explicit `PostMessageW` | Window procedure receives close and destroys HWND |
| `WM_DESTROY` | Synchronously delivered by `DestroyWindow` | Destruction handler runs once |

The message pump uses `PeekMessageW`, `TranslateMessage`, and `DispatchMessageW`. A 64-message upper bound prevents a broken test from waiting indefinitely.

## Evidence and limitations

A passing CI run proves only that the tested Windows runner can create a visible HWND and dispatch these explicitly posted messages through the tested window procedure.

- The key and mouse messages are synthetic queue messages. This probe does not generate physical input, test the OS input stack, keyboard focus, pointer capture, IME, accessibility, or real user interaction.
- `WM_SIZE` is explicitly posted with a known payload; this does not validate every resize path or DPI behavior.
- The test does not implement or emulate AppKit's `NSEvent`, `NSApplication`, run-loop behavior, responder chain, menu handling, or window-server semantics.
- It does not establish CoreGraphics API/ABI compatibility, desktop compositor behavior, or Xcode GUI support.

## Next research boundary

After this probe passes, map AppKit event concepts to their actual Windows mechanisms without treating message-name similarity as behavioral equivalence. Keep physical input, text input/IME, focus, accessibility, window lifecycle, and run-loop integration as separate test areas.

## Reproducibility

The workflow compiles the C source with the MSYS2 UCRT64 GCC toolchain on a Windows x64 GitHub Actions runner, links `user32`, runs the executable, and requires `WIN32_WINDOW_MESSAGE_PROBE_OK`. The CI log and uploaded artifact are the evidence for the exact commit and runner.

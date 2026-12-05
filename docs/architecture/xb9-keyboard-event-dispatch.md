# XB9-8: Synthetic keyboard event dispatch probe

## Goal

Extend XB9-7 from direct key-view selection calls to a bounded synthetic keyboard-event path. The probe creates NSEvent key-down objects and sends them through NSApplication -sendEvent: to a visible, non-key GNUstep window. It observes whether the current first responder receives the event and whether Tab / Shift-Tab changes the first responder.

## Public Apple contract

Apple documents that:

- NSApplication -sendEvent: dispatches events to the appropriate responders; the window indicated by a window-related event receives it for further dispatch.
- NSWindow -sendEvent: dispatches mouse and keyboard events sent by the application object to that window.
- The Cocoa Event Handling Guide identifies Tab as moving to the next key view and Shift-Tab as moving to the previous key view when keyboard interface control is enabled.
- Key-down events are associated with NSResponder -keyDown:.

References:

- NSApplication sendEvent: https://developer.apple.com/documentation/appkit/nsapplication/sendevent%28_%3A%29
- NSWindow sendEvent: https://developer.apple.com/documentation/appkit/nswindow/sendevent%28_%3A%29
- Cocoa Event Handling Guide — Handling Key Events: https://developer.apple.com/library/archive/documentation/Cocoa/Conceptual/EventOverview/HandlingKeyEvents/HandlingKeyEvents.html
- Cocoa Event Handling Guide — Event Architecture: https://developer.apple.com/library/archive/documentation/Cocoa/Conceptual/EventOverview/EventArchitecture/EventArchitecture.html

## GNUstep source evidence

The probe targets the pinned GNUstep GUI revision already used by the headless workflow:

`2c6eaf39892e1942c57a434b59979cc48b9dc9ec`

At that revision, source inspection found:

- NSApplication -sendEvent: handles NSKeyDown, checks key equivalents, and forwards the event to the NSWindow associated with the event.
- NSWindow -sendEvent: dispatches a normal key-down event to its current first responder.
- NSResponder -keyDown: forwards an unhandled event to the next responder.
- NSWindow -keyDown: recognizes Tab and Shift-Tab and calls the corresponding key-view selection method.
- orderFrontRegardless orders a window in without explicitly requesting key-window status.

These are observations of this exact GNUstep source revision, not claims about Apple's implementation.

## Probe

Source: `tests/xb9/gnustep_keyboard_event_dispatch.m`.

The executable:

1. Creates three attached test views and links them into a cyclic key-view loop.
2. Orders the test window front without calling makeKeyWindow or makeKeyAndOrderFront:.
3. Requires the window to be visible, have a nonzero window number, and remain non-key.
4. Makes the first view first responder.
5. Creates a synthetic Tab NSEvent and sends it through NSApplication -sendEvent:.
6. Checks that the original first responder received keyDown: and that focus advanced to the second view.
7. Sends a synthetic Shift-Tab event and checks that the second view received keyDown: and focus returned to the first view.
8. Checks that the window remained non-key after dispatch.

The event uses the key-event factory method exposed by the pinned GNUstep AppKit headers. The executable is compiled with -Wall -Wextra -Werror and run under Xvfb.

Success marker: `XB9_GNUSTEP_KEYBOARD_EVENT_DISPATCH_OK`.

## Verified CI result

PR #53 head commit `0fdec9477f114f47ff90ae6c6febd547072354f1` completed successfully in GNUstep workflow run [#47528832319](https://github.com/actions/runs/47528832319).

Verified from the job log:

- The upstream GNUstep GUI suite reported **4,940 passed, 6 skipped sets, 0 failed**, followed by `All OK!`.
- The four preceding XcodeBridge GNUstep probes completed before the new probe.
- The XB9-8 executable compiled with `clang -Wall -Wextra -Werror`.
- The process emitted `XB9_GNUSTEP_KEYBOARD_EVENT_DISPATCH_OK`.
- The workflow uploaded artifact [15936088222](https://github.com/actions/runs/47528832319/artifacts/15936088222).

The six skipped upstream sets are reported by the test suite; this result must not be described as a fully unskipped suite.

## Interpretation and limitations

This is a synthetic, programmatically dispatched GNUstep/Linux event test. It does not generate physical keyboard input, exercise a hardware keyboard, test the window server's real input capture, enable or verify macOS Full Keyboard Access settings, test accessibility, run Apple's AppKit, or establish Apple API/ABI equivalence. It does not demonstrate Xcode running on Windows.

The passing result establishes only that the tested GNUstep build dispatches these synthetic events through this specific path under Xvfb. The test window is deliberately non-key; this probe therefore does not prove the normal OS policy for routing hardware keyboard input to a key window.

## CI

The probe is a separate step in `.github/workflows/xb9-gnustep-headless.yml`. Compile and execution logs are uploaded with the existing `xb9-gnustep-headless-logs` artifact. A compile error, failed assertion, missing marker, or Xvfb failure fails the workflow.

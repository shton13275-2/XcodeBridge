# XB9-9: Batched keyboard and pointer event routing probe

## Purpose

This probe consolidates basic keyboard and mouse event delivery into one GNUstep/Linux CI executable. It creates a titled NSWindow, installs a custom NSView as first responder, sends a synthetic Command-modified key-down and a synthetic Control-modified left mouse-down through NSApplication -sendEvent:, and checks the callbacks and modifier flags observed by the view. Before dispatch, it verifies that the window is eligible to become key, is visible and key, and that the mouse event resolves to the intended window and hit-tests to the probe view.

## Confirmed GNUstep window precondition

The workflow pins GNUstep GUI revision `2c6eaf39892e1942c57a434b59979cc48b9dc9ec`. In that revision, NSWindow -canBecomeKeyWindow returns YES by default only when the style mask includes NSResizableWindowMask or NSTitledWindowMask. The earlier probe used NSBorderlessWindowMask, so GNUstep rejected the request to make that window key. Calling -activateIgnoringOtherApps: and -makeKeyAndOrderFront: could not override that style-mask rule.

GNUstep's NSWindow -sendEvent: implementation also checks whether the window was key before dispatching NSLeftMouseDown. If it was not key and the view does not accept the first mouse, the initial click is not delivered to that view. The corrected test therefore uses NSTitledWindowMask and asserts key-window state before sending either event.

## What the probe establishes

- A titled synthetic test window is eligible to become key under the pinned GNUstep implementation.
- A synthetic key-down event sent through GNUstep NSApplication reaches the configured first responder.
- The Command modifier flag remains observable in the delivered key event.
- A synthetic left mouse-down at a point inside the view is delivered to that view when the target window is already key.
- The Control modifier flag remains observable in the delivered mouse event.
- The target window remains key after synthetic dispatch.

## Boundaries

This is a synthetic GNUstep/Linux test using the pinned GUI source revision in the repository's headless workflow. It does not exercise physical input devices, a native Windows input stack, macOS WindowServer, Apple AppKit, accessibility settings, text composition/input methods, or Xcode. The result is evidence about the tested GNUstep implementation only; it is not proof of Apple API/ABI or behavioral equivalence.

## CI

The executable is built with Clang warnings-as-errors and run under Xvfb by `.github/workflows/xb9-gnustep-headless.yml`. Success is identified by `XB9_GNUSTEP_INPUT_EVENT_ROUTING_BATCH_OK`. The previous retry runs #47531469526 and #47531475680 failed because the borderless window could not become key; the corrected titled-window probe requires a fresh CI run before success can be claimed.

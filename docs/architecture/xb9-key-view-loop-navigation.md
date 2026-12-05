# XB9-7: NSView key-view loop navigation probe

## Goal

Exercise the AppKit key-view loop APIs using actual GNUstep `NSWindow` and `NSView` objects. This extends XB9-6's first-responder transition probe to the API path used for forward and backward keyboard-interface navigation, without synthesizing physical keyboard events or activating a real window.

## Apple AppKit contract

Apple documents:

- `NSView.nextKeyView` as the view following the current view in the key-view loop. Assigning it configures the next view in that loop.
- `NSView.nextValidKeyView` as the closest following view in the loop that accepts first-responder status.
- `NSView.previousValidKeyView` as the corresponding eligible view in the reverse direction.
- `NSWindow.selectNextKeyView:` as searching for the next candidate, beginning with the current first responder's `nextValidKeyView`, and attempting to make that candidate first responder.
- `NSWindow.selectPreviousKeyView:` as the corresponding reverse-navigation API.

Apple references:
- NSView `nextKeyView`: https://developer.apple.com/documentation/appkit/nsview/nextkeyview
- NSView `nextValidKeyView`: https://developer.apple.com/documentation/appkit/nsview/nextvalidkeyview
- NSView `previousValidKeyView`: https://developer.apple.com/documentation/appkit/nsview/previousvalidkeyview
- NSWindow `selectNextKeyView:`: https://developer.apple.com/documentation/appkit/nswindow/selectnextkeyview%28_%3A%29
- NSWindow `selectPreviousKeyView:`: https://developer.apple.com/documentation/appkit/nswindow/selectpreviouskeyview%28_%3A%29

## Probe

Source: `tests/xb9/gnustep_key_view_loop_navigation.m`.

The test creates a deferred window with three attached NSView subclasses and an explicit cyclic key-view chain. It verifies:

1. The views belong to the tested window.
2. `setNextKeyView:` establishes the configured forward links and reciprocal `previousKeyView` links.
3. The next/previous valid-key-view queries return the expected eligible neighbor.
4. `selectNextKeyView:` advances first-responder status through the loop.
5. `selectPreviousKeyView:` moves first-responder status backward.
6. When the middle view reports that it does not accept first-responder status, valid-view queries and both window navigation methods skip it.

The executable is compiled with `-Wall -Wextra -Werror` and run under Xvfb against the pinned GNUstep GUI build.

Success marker: `XB9_GNUSTEP_KEY_VIEW_LOOP_NAVIGATION_OK`.

## Interpretation and limitations

This is a GNUstep/Linux implementation observation, not execution of Apple's AppKit. It checks explicit key-view-loop links and programmatic selection methods only. It does not synthesize Tab or Shift-Tab key events, activate a key window, test hardware keyboard delivery, validate accessibility behavior, or establish API/ABI equivalence. It does not demonstrate Xcode running on Windows.

## CI

The probe is a separate step in `.github/workflows/xb9-gnustep-headless.yml`. Compile and execution logs are uploaded with the existing `xb9-gnustep-headless-logs` artifact. A compile error, failed assertion, missing marker, or Xvfb failure fails the workflow.

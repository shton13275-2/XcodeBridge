# XB9-6: NSWindow first-responder transition probe

## Goal

Exercise the first-responder transition API on the pinned GNUstep GUI build using actual `NSWindow` and `NSView` instances. This follows XB9-4's responder-chain action contract and XB9-5's automatic view-hierarchy wiring with a separate check of `NSWindow -makeFirstResponder:`.

## Apple AppKit contract

Apple documents the following behavior for `NSWindow -makeFirstResponder:`:

- The current first responder is asked to resign first.
- If it refuses, the transition fails and the current responder remains first responder.
- If it resigns, the proposed responder is asked to become first responder.
- If the proposed responder refuses promotion, the window itself becomes first responder and the method still reports success.
- Passing `nil` requests that the window itself become first responder, after the current responder successfully resigns.

Apple also documents that callers making an explicit request should first check `acceptsFirstResponder` and should not call `makeFirstResponder:` for a responder that returns false.

References:
- NSWindow `makeFirstResponder:`: https://developer.apple.com/documentation/appkit/nswindow/makefirstresponder%28_%3A%29
- NSWindow `firstResponder`: https://developer.apple.com/documentation/appkit/nswindow/firstresponder
- NSResponder `becomeFirstResponder`: https://developer.apple.com/documentation/appkit/nsresponder/becomefirstresponder%28%29
- NSResponder `resignFirstResponder`: https://developer.apple.com/documentation/appkit/nsresponder/resignfirstresponder%28%29
- NSResponder `acceptsFirstResponder`: https://developer.apple.com/documentation/appkit/nsresponder/acceptsfirstresponder

## Pinned GNUstep implementation inspection

The headless workflow pins GNUstep GUI source to commit `2c6eaf39892e1942c57a434b59979cc48b9dc9ec`.

In `Source/NSWindow.m`, `-makeFirstResponder:`:
1. Returns success immediately if the proposed responder is already current.
2. Checks that a non-nil object is an `NSResponder`.
3. Checks `acceptsFirstResponder` before asking the current responder to resign.
4. Returns failure if the current responder refuses to resign.
5. Assigns the proposed responder and asks it to become first responder.
6. Falls back to the window itself if the proposed responder is nil or refuses promotion, then returns success.

The base `NSResponder` implementation in `Source/NSResponder.m` returns true from `becomeFirstResponder` and `resignFirstResponder`, and false from `acceptsFirstResponder`. The probe overrides the relevant methods in a test NSView subclass so the transition outcomes are deterministic.

Pinned source:
- https://github.com/gnustep/libs-gui/blob/2c6eaf39892e1942c57a434b59979cc48b9dc9ec/Source/NSWindow.m
- https://github.com/gnustep/libs-gui/blob/2c6eaf39892e1942c57a434b59979cc48b9dc9ec/Source/NSResponder.m

## Probe

Source: `tests/xb9/gnustep_window_first_responder_transitions.m`.

The test creates a deferred window and two attached NSView subclasses that can independently accept or refuse promotion and resignation. It verifies:

1. Both test views belong to the tested window.
2. A view that accepts promotion becomes the window's first responder.
3. If the current responder refuses resignation, `makeFirstResponder:` returns false and the current responder remains selected.
4. When resignation succeeds but the proposed responder refuses promotion, the window itself becomes first responder and the operation reports success.
5. A later successful promotion selects the proposed view.
6. Passing `nil` returns first-responder status to the window.

The test compiles with `-Wall -Wextra -Werror` and runs under Xvfb in the pinned Ubuntu 24.04 GNUstep/Cairo workflow.

Success marker: `XB9_GNUSTEP_WINDOW_FIRST_RESPONDER_TRANSITIONS_OK`.

## Interpretation and limitations

This is a narrow GNUstep runtime observation on Linux. It does not execute Apple's AppKit, validate Apple's implementation, prove full behavioral equivalence, test key-window activation or physical keyboard delivery, or demonstrate Xcode on Windows.

The test deliberately does not call `makeFirstResponder:` with a view whose `acceptsFirstResponder` returns false. Apple's documentation advises callers to check that property first and not make such a call explicitly. GNUstep's source does perform an early rejection for that case; this source detail is recorded but is not treated as a supported-call behavioral comparison.

## CI

The new executable is a distinct step in `.github/workflows/xb9-gnustep-headless.yml`. Compile and execution logs are included in the existing `xb9-gnustep-headless-logs` artifact. A compile error, failed assertion, missing success marker, or Xvfb failure fails the job.

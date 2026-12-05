# XB9-5: Automatic NSView hierarchy responder-chain probe

## Goal

Exercise responder links created by an actual GNUstep `NSView` hierarchy rather than assigning `setNextResponder:` manually. The probe creates a deferred `NSWindow`, installs a content view, nests two views, and checks the automatically established links and detach/reattach behavior.

## Public contract under test

Apple's AppKit documentation describes a view hierarchy in which a view's next responder is normally its superview; the content view is the boundary connected to its window. Relevant public references:

- NSView overview: https://developer.apple.com/documentation/appkit/nsview
- NSView.nextResponder: https://developer.apple.com/documentation/appkit/nsview/nextresponder
- NSWindow.contentView: https://developer.apple.com/documentation/appkit/nswindow/contentview
- NSResponder.nextResponder: https://developer.apple.com/documentation/appkit/nsresponder/nextresponder

The probe deliberately checks that nested child-to-parent links are established by `addSubview:`, that the view resolves its containing window, and that following the actual next-responder links eventually reaches that window. It does not require the internal implementation to have a particular number of intermediate responder objects.

## GNUstep implementation basis

The workflow pins GNUstep GUI to commit `2c6eaf39892e1942c57a434b59979cc48b9dc9ec`.

In that source revision:

- `NSView -addSubview:` delegates to the positioned variant.
- The positioned variant calls `[aView setNextResponder: self]` as part of adding the view.
- The removal path clears the removed view's next responder.
- `NSWindow` creates a window-decoration view, assigns that decoration view's next responder to the window, and installs the content view through the decoration view.

Source references:

- https://github.com/gnustep/libs-gui/blob/2c6eaf39892e1942c57a434b59979cc48b9dc9ec/Source/NSView.m
- https://github.com/gnustep/libs-gui/blob/2c6eaf39892e1942c57a434b59979cc48b9dc9ec/Source/NSWindow.m
- https://github.com/gnustep/libs-gui/blob/2c6eaf39892e1942c57a434b59979cc48b9dc9ec/Source/GSWindowDecorationView.m

## Probe

Source: `tests/xb9/gnustep_view_hierarchy_responder_chain.m`.

The executable verifies:

1. Adding a child view sets its next responder to its superview.
2. Adding a parent view sets its next responder to the content view.
3. The nested views have the expected superview relationships.
4. The nested child resolves the containing `NSWindow`.
5. Following `nextResponder` from the nested child reaches that window within a bounded traversal.
6. Removing the child clears its superview and next-responder link.
7. Reattaching the child restores the superview and next-responder link, and the chain again reaches the window.

The test runs under Xvfb in the pinned Ubuntu 24.04 GNUstep/Cairo workflow. It uses a deferred window and does not order a visible window on screen. The workflow compiles with `-Wall -Wextra -Werror` and uploads compile/test logs.

Success marker: `XB9_GNUSTEP_VIEW_HIERARCHY_RESPONDER_CHAIN_OK`.

## Interpretation and limitations

A passing result demonstrates only the observed behavior of this pinned GNUstep build on the configured Linux runner. The test does not execute Apple's AppKit and does not establish Apple behavioral equivalence, Apple Objective-C ABI compatibility, rendering equivalence, macOS WindowServer integration, input delivery, or Xcode-on-Windows feasibility.

The test also does not assert that the content view's immediate next responder must be the `NSWindow`; it follows the concrete chain and requires that the chain reaches the window. This avoids treating GNUstep's internal window-decoration view as an automatic failure solely because it is an intermediate responder.

## CI

The probe is a separate workflow step in `.github/workflows/xb9-gnustep-headless.yml`. A compile error, failed assertion, missing success marker, or Xvfb execution failure fails the job. Logs are included in the existing `xb9-gnustep-headless-logs` artifact.

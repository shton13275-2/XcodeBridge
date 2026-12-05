# XB9-5: NSView hierarchy and responder-link contract

## Goal

Verify that adding and removing nested views updates the responder links used by action dispatch. This follows XB9-4, which tested action forwarding through an explicitly configured NSResponder chain.

## Public contract and implementation inspected

Apple's AppKit documentation describes `NSView` as part of a view hierarchy and exposes `addSubview:`, `superview`, and `removeFromSuperview` for managing that hierarchy. The responder-chain API is documented separately by `NSResponder.nextResponder` and `tryToPerform:with:`.

References:
- Apple `NSView`: https://developer.apple.com/documentation/appkit/nsview
- Apple `NSView.addSubview:`: https://developer.apple.com/documentation/appkit/nsview/addsubview%28_%3A%29
- Apple `NSView.superview`: https://developer.apple.com/documentation/appkit/nsview/superview
- Apple `NSResponder.nextResponder`: https://developer.apple.com/documentation/appkit/nsresponder/nextresponder?language=objc
- Apple `NSResponder.tryToPerform:with:`: https://developer.apple.com/documentation/appkit/nsresponder/trytoperform%28_%3Awith%3A%29?changes=__1&language=objc

At the pinned GNUstep GUI revision `2c6eaf39892e1942c57a434b59979cc48b9dc9ec`, `NSView -addSubview:positioned:relativeTo:` calls `[aView setNextResponder: self]` when inserting a child. `NSView -removeSubview:` clears the removed view's superview and calls `[aView setNextResponder: nil]`.

Pinned source:
- Add child: https://github.com/gnustep/libs-gui/blob/2c6eaf39892e1942c57a434b59979cc48b9dc9ec/Source/NSView.m#L928-L937
- Remove child: https://github.com/gnustep/libs-gui/blob/2c6eaf39892e1942c57a434b59979cc48b9dc9ec/Source/NSView.m#L1059-L1069

## Executable probe

Source: `tests/xb9/gnustep_nsview_responder_hierarchy.m`

The test creates three nested views: an action-handling root view, a middle view, and a leaf view. It verifies:

1. `addSubview:` establishes the expected `superview` links.
2. The leaf's `nextResponder` becomes the middle view, and the middle view's `nextResponder` becomes the root view.
3. An action sent from the leaf traverses the hierarchy to the root, preserving the sender and invoking the handler exactly once.
4. Removing the middle view clears its own superview and its responder link to the root.
5. The leaf remains linked to the detached middle view, but action dispatch no longer reaches the detached root.

Success marker: `XB9_GNUSTEP_NSVIEW_RESPONDER_HIERARCHY_OK`.

The probe is compiled and executed in the pinned GNUstep Ubuntu 24.04 / Cairo / Xvfb workflow. It does not create an `NSWindow`; it deliberately tests only view-to-superview responder links. It does not test the content-view-to-window responder link, automatic key-view behavior, first-responder selection, or live mouse/keyboard event delivery.

## Interpretation and limits

A passing result establishes only that this pinned GNUstep build exhibits the tested nested-view responder-link behavior. The Apple documentation is the API-contract reference, but the executable runs against GNUstep on Linux, not Apple's AppKit.

This does not establish broad AppKit equivalence, Apple Objective-C ABI compatibility, macOS WindowServer or CoreGraphics behavior, or the ability to run Xcode on Windows. The view hierarchy test is a small behavioral probe, not a compatibility certification.

## CI

The workflow `.github/workflows/xb9-gnustep-headless.yml` runs this probe after the upstream GNUstep GUI suite and XB9-4 responder-chain probe. Its compile and execution logs are included in the existing workflow artifact.

# XB9-4: GNUstep responder-chain contract probe

## Goal

Add the first XcodeBridge-owned executable contract check against the pinned GNUstep GUI build. This is intentionally narrower than the upstream GNUstep GUI suite: it exercises the public `NSResponder` action-dispatch behavior used by the responder chain.

## Contract selected

Apple's public AppKit documentation for `NSResponder` specifies that:

- `nextResponder` identifies the next responder, or is nil when there is none.
- `tryToPerform:with:` invokes the action on the receiver when it responds.
- Otherwise, the same action and argument are forwarded to the next responder.
- The method returns false if no responder in the chain handles the action.

References:
- Apple `NSResponder.nextResponder`: https://developer.apple.com/documentation/appkit/nsresponder/nextresponder?language=objc
- Apple `NSResponder.tryToPerform:with:`: https://developer.apple.com/documentation/appkit/nsresponder/trytoperform%28_%3Awith%3A%29?changes=__1&language=objc
- Apple `NSResponder` overview: https://developer.apple.com/documentation/appkit/nsresponder?changes=_5_7&language=objc

The pinned GNUstep header declares `nextResponder`, `setNextResponder:`, and `tryToPerform:with:`. Its implementation returns the stored next responder and forwards `tryToPerform:with:` to that responder when the receiver does not implement the selector:
https://github.com/gnustep/libs-gui/blob/2c6eaf39892e1942c57a434b59979cc48b9dc9ec/Source/NSResponder.m

## Probe

Source: `tests/xb9/gnustep_responder_chain_contract.m`

The test constructs a chain with two plain `NSResponder` instances followed by one test subclass that alone implements the action, then verifies:

1. The configured next-responder links are observable through the getter.
2. An action absent from the leaf and middle responders is forwarded to the target.
3. The target receives the action exactly once and receives the same sender object.
4. Removing the middle-to-target link makes the action return NO.
5. The detached target is not invoked through the shortened chain.

The probe compiles with Clang using the `gnustep-config` Objective-C and GUI linker flags, then executes in the same Ubuntu 24.04 job after the pinned GNUstep build and upstream GUI suite. It does not create a window or require a physical display. Compile and execution logs are uploaded with the existing workflow artifact.

Success marker: `XB9_GNUSTEP_RESPONDER_CHAIN_CONTRACT_OK`.

## Interpretation

A passing probe demonstrates that the tested pinned GNUstep build satisfies this small, explicitly selected responder-chain contract. The Apple documentation provides the reference contract; the executable is run only against GNUstep on Linux.

It does **not** demonstrate that Apple AppKit was executed, that GNUstep is behaviorally equivalent to AppKit as a whole, that the Apple Objective-C ABI is compatible, or that macOS services, rendering, input routing, or Xcode work on Windows. It also does not test the automatic responder-chain construction performed by a real NSWindow/NSView hierarchy; links are set explicitly in this probe.

## CI evidence

The workflow is `.github/workflows/xb9-gnustep-headless.yml`. It builds the pinned GNUstep 2.2 stack, runs the upstream GUI suite, then compiles and runs this project-owned test. The new probe is treated as a separate required step, so a compile failure, assertion failure, or missing success marker fails the job.


# XB4 completion record

## Status

The planned XB4 work units W1–W7 have been implemented in the stacked Draft pull requests and their recorded PR-head CI checks passed. This marks completion of the current XB4 research plan, not completion of an AppKit compatibility layer.

## Work units and evidence

| Work unit | Result | CI evidence |
|---|---|---|
| W1 | Two-window Win32 HWND lifecycle observation | Windows API run `47021488317` |
| W2 | Host-independent logical view hierarchy | Windows API run `47022722870` |
| W3 | Deterministic Win32 input normalization | Windows API run `47023565652` |
| W4 | Input-to-view dispatch | Dispatch `47025072839`; Python `47025073008`; Mach-O LLVM `47025072919`; Windows API `47025072945` |
| W5 | Explicit event propagation outcomes | Event propagation `47026811031`; Python `47026811202`; dispatch regression `47026811166`; Mach-O LLVM `47026811075` |
| W6 | Focus lifecycle | Windows MSVC `47027253839` and latest-head run `47027384929` |
| W7 | Explicit focus traversal order | Windows MSVC `47027547349` |

Earlier XB4 platform probes separately established narrow build-and-run evidence for selected GNUstep Foundation, CoreBase, Objective-C runtime, Swift Foundation, Cairo Win32 drawing, and GDI+ host APIs. Their detailed versions and limits remain in `xb4-api-probe-plan.md`, `xb4-compatibility-landscape.md`, and `xb4-coregraphics-probe.md`.

## What XB4 established

- The tested Windows host APIs can create and observe the Win32 windows and lifecycle events covered by W1.
- The project can maintain a deterministic, host-independent logical view tree and dispatch test events through it.
- The tested Win32 messages can be normalized into the project-defined input records.
- The project-defined event propagation and focus policies pass their deterministic Windows MSVC probes.
- Selected third-party and Windows host libraries can provide limited native Windows Foundation-like, runtime, and drawing functionality for the exact tested cases.

## What XB4 did not establish

- No AppKit classes or Apple AppKit ABI are implemented.
- The project-owned view tree, event bubbling, focus lifecycle, and traversal rules are not asserted to match AppKit behavior.
- GNUstep is not established as an Apple Objective-C runtime or Foundation/CoreFoundation binary replacement.
- Swift Corelibs Foundation is not established as Apple's Foundation implementation.
- Cairo and GDI+ probes are not CoreGraphics implementations and do not establish CoreGraphics ABI compatibility.
- No Apple SDK, Xcode binary, Apple framework binary, Darwin service, Mach IPC, dyld, or prebuilt Apple object file was executed.
- Xcode has not been launched on Windows.

## Next stage

XB5 begins a separate Swift runtime/API compatibility investigation. The first task is to record the exact Windows Swift toolchain, target configuration, runtime libraries, and executable dependencies as machine-readable evidence. Subsequent claims must remain scoped to observed symbols, headers, and runtime behavior.

## Pull request handling

The XB4 work remains in stacked Draft pull requests and has not been merged. CI success is not a substitute for reviewing the combined branch history or merge ordering.

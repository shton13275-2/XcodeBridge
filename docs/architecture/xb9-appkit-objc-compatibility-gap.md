# XB9-1: AppKit and Objective-C compatibility gap assessment

## Purpose

Redirect research from additional project-owned Windows UI simulations toward the compatibility boundaries that actually determine whether macOS applications such as Xcode can run.

This document audits existing repository evidence against Apple's published AppKit and Objective-C runtime documentation. It is a research plan and gap assessment; it does not claim implementation or compatibility.

## Executive finding

The repository already contains earlier AppKit-inspired models and probes:

- XB4 includes a logical view tree, input normalization, focus traversal/lifecycle, and event propagation models.
- XB8 adds a Win32/Cairo host integration and additional view, drawing, clipping, lifecycle, focus, and pointer-capture tests.
- XB4 includes an Objective-C source probe that uses Foundation and Objective-C runtime APIs to look up a class, register a selector, inspect method metadata, allocate an object, and dispatch a method.

These tests are useful for validating the project's own models and host primitives. They do not execute Apple's AppKit or Apple's Objective-C runtime. The XB4 Objective-C probe is compiled against whichever Foundation/runtime the test environment supplies; the probe's source alone does not establish that the environment is Apple's runtime.

The next meaningful work is therefore not another Win32 view simulation. It is to identify the Apple-specific runtime and framework contracts that existing tests do not cover, then test candidate implementations only where the environment and licensing permit.

## Verified Apple platform facts

### AppKit object and event model

Apple documents that:

- `NSApplication`, `NSWindow`, and `NSView` inherit from `NSResponder`.
- The responder model consists of event messages, action messages, and the responder chain.
- AppKit hit-tests the view hierarchy to select the innermost view under the pointer before dispatching a mouse event.
- `NSWindow` maintains its view hierarchy; that hierarchy participates in both drawing and event handling.
- `NSView` provides drawing, printing, and event-handling infrastructure.
- AppKit exposes behavior beyond a generic parent-to-child event model, including first-responder acceptance, key-view loops, key equivalents, and event-specific methods.

Official references:
- AppKit mouse, keyboard, and trackpad: https://developer.apple.com/documentation/appkit/mouse-keyboard-and-trackpad
- NSResponder: https://developer.apple.com/documentation/appkit/nsresponder
- NSView: https://developer.apple.com/documentation/appkit/nsview
- AppKit event handling: https://developer.apple.com/documentation/appkit/event-handling

### Objective-C runtime

Apple describes the Objective-C runtime as the dynamic-language support library linked by Objective-C applications. The macOS runtime is implemented in `/usr/lib/libobjc.A.dylib`, and Apple's documentation explicitly says the macOS implementation is unique to Mac platforms. The documented API includes class/selector/method metadata and message-dispatch entry points such as `objc_msgSend`.

Official reference:
- Objective-C Runtime: https://developer.apple.com/documentation/objectivec/objective-c-runtime

Consequently, compiling Objective-C source on Windows or running a GNUstep runtime test cannot by itself prove Apple runtime ABI compatibility. A candidate must be assessed for its runtime ABI, metadata representation, message dispatch, ownership/lifetime rules, and the exact symbols expected by the target binary.

### Foundation dependency

Apple describes Foundation as a base layer used throughout its platform SDKs, providing fundamental data types and services. AppKit and application code depend on framework services beyond view drawing and event routing.

Official reference:
- Foundation: https://developer.apple.com/documentation/foundation

The repository's XB7-10 result found that the tested Windows 2025 and Ubuntu 24.04 runner configurations could not find the Foundation SDK header or link the Foundation framework without an Apple SDK. This is a result for those exact runner images and toolchains, not a universal claim about all Windows environments.

## Existing repository evidence and its limits

| Existing work | What it verifies | What it does not verify |
|---|---|---|
| XB4 logical view tree and event propagation | Project-defined hierarchy, hit testing, event bubbling and handler decisions | Apple's NSView/NSResponder implementation or exact AppKit dispatch semantics |
| XB4 focus traversal/lifecycle | Project-defined focus and visibility state transitions | NSWindow first-responder acceptance, key-view loop, key equivalents, or AppKit activation |
| XB8 Win32/Cairo integration | Windows HWND lifecycle, Cairo rendering, logical view behavior, clipping and repaint | NSWindow, CoreGraphics, Core Animation, or AppKit behavior |
| XB4 Objective-C runtime probe | The tested toolchain can compile/run the small Objective-C program and exercise the APIs it provides | That the runtime is Apple's `libobjc.A.dylib`, or that Apple metadata/ABI is compatible |
| XB5 Swift ABI probes | A bounded set of Swift layouts and C bridge calls match in the tested cases | Objective-C runtime compatibility or Apple framework compatibility |
| XB7 Foundation boundary | The tested Windows/Linux runner images lack the Apple Foundation SDK interface in the inspected configuration | That all possible licensed Apple-hosted environments lack Foundation |

Important repository files:
- `tests/xb4/objective_c_runtime_probe.m`
- `tests/xb4/appkit_event_propagation_probe.c`
- `docs/architecture/xb4-appkit-window-event-map.md`
- `docs/architecture/xb4-compatibility-landscape.md`
- `docs/architecture/xb5-abi-runtime-behavior.md`
- `docs/architecture/xb7-foundation-framework-boundary.md`
- `docs/architecture/xb8-focus-capture-lifecycle.md`

## Compatibility dimensions that must remain separate

1. **Source/API compatibility:** source can compile against an API with matching declarations.
2. **Behavioral compatibility:** runtime behavior matches the relevant Apple contract.
3. **ABI compatibility:** binary interfaces match, including calling conventions, object/runtime metadata, symbol names, ownership, and layout.
4. **Framework availability:** required Apple frameworks and resources are present and linkable.
5. **Operating-system compatibility:** required Darwin services, process model, IPC, security, loader, graphics, and system integration exist.
6. **Product compatibility:** the complete Xcode application and its toolchain can launch and perform a real supported workflow.

Passing one dimension does not imply the next.

## Research priorities

### XB9-1 — this assessment

- Record the existing AppKit/Objective-C tests and their exact evidence boundaries.
- Ground the AppKit and Objective-C model in current Apple documentation.
- Identify missing Apple-specific semantics and runtime contracts.
- Stop treating additional generic Win32 UI simulations as progress toward Xcode launch.

### XB9-2 — Objective-C runtime candidate inventory

- Inspect publicly documented candidate runtimes, starting with GNUstep libobjc2 and the runtime selected by the GNUstep Windows toolchain.
- Record runtime ABI selection, supported platforms, public symbols, class/selector/method metadata mechanisms, dispatch entry points, and known platform-specific assumptions.
- Compare these documented contracts with Apple's public runtime documentation.
- Do not label similarly named APIs or a successful Objective-C build as Apple ABI compatibility.
- Do not download Apple SDKs, Xcode, Apple framework binaries, or private Apple components onto Windows/Linux runners.

### XB9-3 — AppKit contract inventory

- Convert Apple's public AppKit documentation into a symbol/behavior matrix for the minimum application lifecycle: NSApplication, NSWindow, NSView, NSResponder, NSEvent, first responder, key-view loop, menus/actions, text input, and drawing.
- Mark each item as documented, present in a candidate implementation, tested, missing, or unknown.
- Prefer direct tests against a candidate AppKit implementation over another project-owned imitation.
- Explicitly record any behavior that cannot be tested without a compliant macOS environment.

### XB9-4 — dependency and launch blockers

- Join the AppKit and runtime inventories to the existing Mach-O, Foundation, SDK, and Darwin-service findings.
- Identify the smallest real application dependency set that can be tested lawfully.
- Do not claim Xcode launch feasibility until an actual Xcode-compatible runtime/framework/OS stack has been demonstrated.

## Decision gates

- If the candidate runtime uses a different ABI, treat it as a possible source-porting/runtime-rebuild path, not a drop-in loader for Apple-compiled binaries.
- If AppKit is experimental or incomplete in the candidate, record each missing behavior; do not infer Xcode support from header presence.
- If required Apple SDK/framework inputs are unavailable under the project's licensing policy, keep the relevant test blocked rather than substituting fabricated headers or binaries.
- A research stage is complete only when its sources, exact tested environment, commands, results, and limitations are documented.

## Current assessment

**Verified:** the repository has useful Windows host/UI models, a bounded Objective-C runtime source probe, Swift ABI samples, Mach-O analysis, and a documented Foundation SDK boundary on the tested runners.

**Not demonstrated:** Apple's Objective-C runtime ABI on Windows, AppKit behavioral compatibility, Apple Foundation/CoreFoundation binary compatibility, CoreGraphics/Quartz compatibility, complete Darwin system compatibility, or Xcode launch/build.

**Recommendation:** prioritize XB9-2 and XB9-3. Pause further XB8-style model-only UI expansion unless a concrete Apple-documented behavior gap requires a focused test.

# XB9-115: Framework compatibility design

## Goal

Define how XcodeBridge will assess and implement the Apple framework surface
needed by an unmodified macOS application. This design turns XB9-114's
dependency relationships into a testable compatibility program.

This is a design artifact. It does not implement an Apple framework, establish
that a specific Xcode release depends on every family listed below, or claim
that Xcode can launch on Windows.

## 1. Keep two strategies separate

### Apple-binary compatibility (the project goal)

The target is an Apple-built Mach-O image calling Apple framework/runtime
interfaces. The guest-facing interface must preserve the relevant Darwin
symbols, data layouts, calling conventions, object ownership rules, metadata,
and observable behavior. Windows APIs may provide backend services, but must
not leak their ABI into the guest interface.

The current executable-entry and SysV-to-Win64 work is x86_64-oriented. The
supported architecture must be selected from a pinned Xcode release's actual
Mach-O slices; an ARM64 metadata reader is not an ARM64 execution path.

### Source-porting / rebuild compatibility (separate research path)

GNUstep Base, GNUstep GUI, and libobjc2 can be candidates for applications
whose source can be rebuilt against those implementations. That path changes
the runtime/framework implementation and may require source changes. It is
not a drop-in replacement for Apple-built Xcode binaries.

A successful GNUstep build or test must never be reported as Apple runtime or
AppKit binary compatibility.

## 2. Compatibility dimensions and evidence vocabulary

Track each framework contract independently across these dimensions:

| Dimension | Required evidence | Insufficient evidence |
|---|---|---|
| API surface | Exact public symbols, types and constants for a pinned SDK or documented contract | Header names or a similarly named class |
| Symbol availability | Exact export resolves with correct weak/re-export behavior | A stub that merely satisfies linking |
| ABI | Calling convention, parameter/return layout, structure packing, object metadata, ownership and callback rules match | Same CPU architecture or same C function name |
| Behavior | Focused tests demonstrate documented behavior and edge cases | Source code exists or an upstream test passes |
| Resources | Bundle lookup, resource formats, localization, nib/storyboard and asset behavior are verified where required | File presence alone |
| OS integration | Required filesystem, IPC, security, input, graphics, process and service behavior is implemented | A Windows API with a similar name |
| Product workflow | Pinned application completes a defined end-to-end workflow | Framework smoke test or empty window launch |

Use these statuses on individual rows, not one blanket status per framework:

- `not_inventoried`: no target-specific dependency evidence;
- `identified`: a symbol, class, resource or service requirement is observed;
- `contract_documented`: the guest-visible contract is written down;
- `symbol_verified`: exact export and resolution behavior are verified;
- `abi_verified`: binary boundary tests pass for the pinned target;
- `behavior_verified`: semantic conformance tests pass;
- `os_integrated`: required Windows backend/service behavior is tested;
- `workflow_verified`: the pinned Xcode workflow passes end to end;
- `blocked`: a prerequisite or permitted test environment is unavailable.

A framework is not "compatible" merely because one row reaches
`symbol_verified`.

## 3. Framework-family priority map

The following is a **candidate implementation order**, not a measured list of
dependencies of a real Xcode.app. XB9-114 does not yet have a genuine Xcode
bundle scan to supply that evidence. Reorder this map when a pinned, lawfully
obtained Xcode bundle inventory is available.

| Priority | Framework / subsystem family | Guest-facing contract to inventory | Windows backend candidate | Principal blockers |
|---|---|---|---|---|
| P0 | Apple Objective-C runtime (`libobjc.A.dylib`) | `objc_msgSend` family, class/selector/protocol metadata, method encodings, categories, ivars, ARC, weak references, associated objects, blocks, exceptions and initialization | Dedicated guest runtime and ABI-aware dispatch bridge | Apple runtime ABI and compiler-generated dispatch differ from tested GNUstep/libobjc2 configuration |
| P0 | CoreFoundation | CF type identity, retain/release, strings, collections/callbacks, data, URLs, run loops, notifications, allocators and bridging | Host memory/collection/event primitives behind guest-compatible objects | Toll-free bridging, callback ABI, ownership, Unicode and run-loop semantics |
| P0 | Foundation | Object lifetime, strings/collections, data, URLs/resources, bundles, errors, files, notifications, timers/run loops, operations and concurrency APIs actually observed in the target | Win32 filesystem/thread primitives and selected portable implementations | Depends on Objective-C runtime and CoreFoundation; broad behavior surface and Darwin assumptions |
| P0 | libdispatch (runtime library, not an Apple Framework bundle) | Queue ordering, sync/async, groups, semaphores, sources, timers, QoS, cancellation and object lifetime | Windows thread pool and synchronization primitives | Scheduling semantics, callback ABI, source integration and run-loop interaction |
| P1 | CoreGraphics | Context state, paths, transforms, clipping, color spaces, images, gradients, bitmap surfaces and drawing lifetime | GDI+/Direct2D/Cairo candidate backends | Coordinate conventions, pixel formats, color management, text integration and rendering parity |
| P1 | CoreText | Font discovery, shaping, glyph runs, metrics, line breaking and font object lifetime | DirectWrite candidate backend | Font fallback, shaping, glyph metrics and CoreGraphics interoperability |
| P1 | QuartzCore / CoreAnimation | Layer trees, transactions, implicit/explicit animations, timing, compositing, backing stores and display synchronization | DComp/D3D or another compositor backend | Transaction timing, layer semantics and AppKit drawing synchronization |
| P1 | AppKit | Application lifecycle, windows, views, responder chain, first responder, event routing, menus/actions, text input, drag/drop and accessibility | Win32 HWND/input plus drawing and text backends | Depends on runtime, Foundation, graphics, text and macOS services |
| P2 | Security | Keychain, trust evaluation, certificates, identities, signing-related queries and authorization contracts actually imported | Windows CNG/DPAPI/Certificate Store only where semantics map | Keychain and code-signing semantics are not equivalent to Windows credential storage |
| P2 | CoreServices / LaunchServices / UniformTypeIdentifiers | Bundle/type metadata, URL and document-type registration, file-type identifiers, launch/open routing and metadata queries | Windows shell, registry and file-association services behind explicit translations | macOS bundle conventions, type conformance and launch-services semantics |
| P2 | Metal | Device discovery, resources, command queues/buffers, render/compute pipelines, synchronization and shader library handling | D3D12 candidate backend | Metal/D3D12 semantic mismatch, shader formats, synchronization, feature sets and display integration |
| P3 | Other/private frameworks and services | Only exact symbols, classes, resources and service calls found in the pinned Xcode dependency closure | Case-by-case | Unknown until a genuine inventory exists; private API and signing constraints may block reproduction |

### Priority interpretation

- **P0** is a prerequisite for many Objective-C-based framework clients. It
  does not mean every API must be complete before a small experiment can run.
- **P1** is the main interactive GUI stack. AppKit must be evaluated with its
  graphics, text and event dependencies, not as an isolated window library.
- **P2** is conditional on the exact Xcode version, selected features and
  imported-symbol inventory. A minimal IDE launch may need a different set
  from signing, simulator or device workflows.
- **P3** is evidence-driven. Avoid speculative implementation before the
  dependency inventory shows that it matters.

## 4. Framework-specific design rules

### 4.1 Objective-C runtime, CoreFoundation and Foundation

These form the object/runtime base, not three independent libraries.

- Treat Apple class/object metadata as a guest ABI. Do not reinterpret
  libobjc2 private class structures as Apple runtime structures.
- Implement or translate the exact message-send entry points emitted by the
  pinned Darwin compiler, including super dispatch and return variants
  observed in relocations or disassembly.
- Track runtime initialization, class registration, category attachment,
  selector identity, method type encodings, protocol metadata, ARC/weak
  behavior, associated objects, blocks and exception boundaries separately.
- Implement CF reference counting and callback contracts before claiming
  toll-free CF/NS object interchange. Similar method names do not prove an
  object can cross between runtimes.
- Preserve guest-visible ownership and callback lifetimes. Never pass a guest
  callback directly into a Win64 API without a signature-specific call gate
  and an explicit lifetime rule.
- Add Foundation APIs only when required by the measured dependency/import
  inventory. Each class or function needs API, ABI and behavior tests.

### 4.2 Graphics, text, animation and AppKit

- Keep guest-facing CoreGraphics/QuartzCore/AppKit contracts independent of
  the Windows renderer. Cairo, GDI+ or Direct2D availability is backend
  evidence, not API compatibility.
- Separate drawing correctness from window-system behavior: context state,
  invalidation, clipping, coordinate conversion and pixel output need tests
  apart from HWND creation, event pumping and activation.
- Model AppKit paths explicitly: window dispatch, hit testing, responder-chain
  forwarding, first-responder acceptance, key-view movement, menu key
  equivalents, text input and drag/drop are distinct behavior contracts.
- Treat accessibility, services, printing, text services and window
  management as OS-service dependencies, not cosmetic UI features.
- Test text rendering independently from general drawing. Matching a bitmap
  or font API name does not prove CoreText behavior.

### 4.3 Security, system frameworks and Metal

- Map only security and launch-services calls actually present in the target
  dependency closure. Do not silently replace Keychain or code-signing checks
  with an unrelated Windows store operation.
- Preserve explicit unavailable/unsupported responses where semantics cannot
  be reproduced. A false success can create unsafe trust decisions or corrupt
  application state.
- Metal is a distinct major backend project. A D3D12 command queue or shader
  compiler is not automatically a Metal implementation. First inventory the
  imported Metal surface and shader formats for the selected Xcode release.
- Keep private frameworks as unresolved research items until their use,
  licensing constraints and replacement strategy are reviewed independently.

## 5. Dependency-to-implementation workflow

1. **Pin the target:** record Xcode product version/build, macOS SDK/build,
   supported CPU slices and source of legally obtained bundle metadata.
2. **Complete the evidence inventory:** run XB9-114 against that bundle and
   retain the JSON report. Distinguish direct imports from transitive
   dependencies, weak loads, re-exports, upward loads, lazy loads and
   context-dependent run paths.
3. **Normalize requirements:** group imported symbols, Objective-C class and
   selector references, Swift runtime requirements, resources and external
   OS services by framework and architecture.
4. **Select a vertical slice:** choose one small dependency path from a real
   image, not a hypothetical full framework. Record why it is on the critical
   path.
5. **Define the contract:** write exact symbols, argument/return layouts,
   ownership, error behavior, callbacks, initialization order and observable
   behavior before implementation.
6. **Implement behind the guest ABI:** keep Windows types and handles behind
   an explicit adapter. Preserve guest memory ownership and failure states.
7. **Prove each layer:** run symbol, ABI, semantic and Windows integration
   tests independently. Attach raw evidence and identify untested conditions.
8. **Re-run the application path:** load the same image/closure and compare
   observed failures. Promote a contract only when new evidence supports it.

## 6. Test architecture and promotion gates

Each contract record should contain at least:

`framework`, `symbol_or_type`, `target_release`, `architecture`,
`dependency_role`, `api_status`, `symbol_status`, `abi_status`,
`behavior_status`, `os_status`, `test_id`, `evidence_uri`,
`known_limits`.

| Level | Test | Pass criterion | What it does not prove |
|---|---|---|---|
| F0 | Static dependency observation | Exact image/symbol/reference and architecture recorded | Framework behavior or runtime loading |
| F1 | Symbol and metadata resolution | Required export/metadata references resolve with correct weak/re-export behavior | ABI safety or semantics |
| F2 | ABI conformance | Registers, stack, aggregate layout, callbacks, ownership and return values match the pinned target | Complete API behavior |
| F3 | Behavioral conformance | Documented input/output, lifecycle, error and edge-case tests pass | Host OS integration |
| F4 | Windows backend integration | Files, threads, input, drawing, text, IPC or security backend passes focused tests | Xcode product compatibility |
| F5 | Product workflow | Pinned Xcode completes a named workflow without required unimplemented calls | Other Xcode versions or workflows |

A framework contract may only be called `implemented` when required F1,
F2 and F3 rows pass; F4 is also mandatory whenever the contract depends on a
Windows host service. F5 is reserved for product-level workflow status, not
a framework component.

## 7. Current evidence and blockers

- XB9-114 provides static framework path/dependency correlation over discovered
  Mach-O images. It does not inspect `Info.plist`, identify a canonical
  framework executable, resolve all dyld contexts, or verify Apple SDK
  availability.
- The Windows 2025 and Ubuntu 24.04 Foundation probes reported
  `Foundation/Foundation.h` and the Foundation framework missing in those
  runner configurations. This is specific to those hosts, not every licensed
  Apple development environment.
- The inspected GNUstep/libobjc2 configuration uses a different runtime ABI
  and Windows calling convention from the Apple Darwin code-generation path.
  Similar public API names do not prove Apple binary compatibility.
- The pinned GNUstep GUI headless workflow passed upstream tests on
  Ubuntu/Cairo/Xvfb. That validates the tested GNUstep build only, not Apple
  AppKit, Windows GUI support, or Xcode.
- Existing AppKit inventory identifies substantial legacy source/test
  coverage in GNUstep GUI alongside modern API gaps and unverified Apple
  behavior.

Relevant project evidence:

- `docs/architecture/xb9-114-framework-dependency-inventory.md`
- `docs/architecture/xb9-appkit-contract-inventory.md`
- `docs/architecture/xb9-appkit-objc-compatibility-gap.md`
- `docs/architecture/xb9-apple-runtime-contract-diff.md`
- `docs/architecture/xb9-objective-c-runtime-candidate-inventory.md`
- `docs/architecture/xb9-gnustep-headless-test-feasibility.md`
- `docs/architecture/xb9-73-objective-c-message-dispatch-abi.md`
- `docs/architecture/xb7-foundation-framework-boundary.md`

## 8. Decision gates and next milestones

### XB9-115 — this design

- Define Apple-binary compatibility separately from source-porting.
- Establish shared status vocabulary and F0-F5 test model.
- Prioritize framework families without pretending a real Xcode dependency
  closure has been observed.

### XB9-116 — Objective-C runtime ABI contract

Before implementing a broad Foundation surface, define a pinned x86_64
Darwin runtime contract from observable public ABI/compiler evidence. Include
message-send/super-send variants, class and selector metadata, initialization,
ARC/weak/associated-object behavior, blocks, exceptions and guest-to-host
call-gate requirements. Unobservable/private requirements remain unknown
rather than guessed.

### XB9-117 — minimal CoreFoundation/Foundation vertical slice

Choose a small, measurable set of types and operations from the first
available real dependency/import inventory. Implement them behind the guest
ABI, with focused lifetime, error, callback and behavior tests. Do not try
to implement all Foundation classes at once.

### XB9-118 — Foundation/CoreFoundation integration evidence

Exercise the selected vertical slice through a real Mach-O fixture importing
the actual required symbols, then test dependency binding, runtime
initialization, object lifetime and teardown in the Windows host.

### Later gates

CoreGraphics/CoreText/QuartzCore and AppKit follow only after the runtime and
base-object contract is sufficiently stable. Security, CoreServices, Metal,
XPC/Mach services and further frameworks are prioritized from the genuine
Xcode dependency closure and the target workflow.

## Completion criteria

XB9-115 is complete when this document is present in the PR, the evidence
limits and two compatibility strategies are explicit, every major framework
family has a contract/priority/test direction, and the implementation
sequence has measurable promotion gates. Completing this design does not
imply implementation or product compatibility.

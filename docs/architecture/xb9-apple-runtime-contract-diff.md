# XB9-11: Apple Objective-C Runtime and GNUstep/libobjc2 contract comparison

## Purpose

Compare the public Apple Objective-C Runtime contract with the documented GNUstep/libobjc2 implementation at source level. The goal is to identify concrete compatibility risks that matter to an Apple-binary compatibility layer, rather than add another GNUstep-only smoke test.

This is a documentation audit. It does not execute Apple's runtime, inspect private Apple binaries, or claim binary compatibility.

## Sources and pinned evidence

Apple documentation consulted:

- Objective-C Runtime overview and API reference: https://developer.apple.com/documentation/objectivec/objective-c-runtime
- Objective-C Runtime module: https://developer.apple.com/documentation/objectivec
- `objc_msgSend` dispatch contract: https://developer.apple.com/documentation/objectivec/objc_msgsend
- `objc_loadWeak`: https://developer.apple.com/documentation/objectivec/objc_loadweak(_:)
- `objc_storeWeak`: https://developer.apple.com/documentation/objectivec/objc_storeweak(_:_)

- Apple's open-source macOS Objective-C header (`objc.h`), pinned to objc4-951.1: https://github.com/apple-oss-distributions/objc4/blob/fb265098298302243cd7eeaa1f63f0ba7786dd9a/runtime/objc.h

GNUstep/libobjc2 source was inspected at commit `d0b8a0401d030a23e1ca1218290b83b9ba892ed6` (2026-12-02):

- Runtime API policy: https://github.com/gnustep/libobjc2/blob/d0b8a0401d030a23e1ca1218290b83b9ba892ed6/API
- Runtime declarations: https://github.com/gnustep/libobjc2/blob/d0b8a0401d030a23e1ca1218290b83b9ba892ed6/objc/runtime.h
- Runtime capability declarations: https://github.com/gnustep/libobjc2/blob/d0b8a0401d030a23e1ca1218290b83b9ba892ed6/objc/capabilities.h
- Message dispatch declarations: https://github.com/gnustep/libobjc2/blob/d0b8a0401d030a23e1ca1218290b83b9ba892ed6/objc/message.h
- Runtime project ABI overview: https://github.com/gnustep/libobjc2/blob/d0b8a0401d030a23e1ca1218290b83b9ba892ed6/README.md

The source revision is pinned so that future changes to the upstream default branch do not silently change the basis of this assessment.

## Findings

### 1. Similar public API names do not mean the runtimes share an ABI

Apple explicitly describes the macOS Objective-C runtime implementation as unique to Mac platforms and says its reference documents the macOS implementation. The API reference exposes runtime operations such as class/method inspection, weak-reference helpers, associated objects, and message dispatch.

GNUstep/libobjc2 states that it aims to implement the APIs in Apple's Objective-C Runtime Reference. This is an API-compatibility goal, not a statement that its binary ABI is Apple's ABI. The same GNUstep documentation marks additional interfaces as non-portable.

**Assessment:** API overlap is useful for source portability and framework reimplementation. It is not sufficient evidence that an Apple-compiled Mach-O image can call into libobjc2 safely.

### 2. Runtime ABI and message-dispatch entry points are a primary blocker

The libobjc2 project documents three ABI selections:

- GCC ABI: `-fobjc-runtime=gcc`
- GNUstep 1.9 ABI: `-fobjc-runtime=gnustep-1.9`
- GNUstep 2.0 ABI: `-fobjc-runtime=gnustep-2.0`

Its API notes say that the older/GCC-compatible path uses `objc_msg_lookup()` and `objc_msg_lookup_super()`, while the new GNUstep ABI uses `objc_msg_lookup_sender()` instead of `objc_msg_lookup()`.

Apple's public dispatch documentation describes compiler-generated message calls through the `objc_msgSend` family, including `objc_msgSendSuper` and structure-return variants where applicable. libobjc2 also declares some `objc_msgSend` entry points, but its own header warns that these are not available on every architecture and recommends lookup-plus-IMP dispatch as the more portable route. It further warns that calling conventions can differ between operating systems even on the same CPU architecture.

**Assessment:** this is a concrete ABI/code-generation boundary, not just a missing API name. A compatibility layer cannot assume that an Apple compiler's dispatch sequence, register/return convention, or super-send sequence matches the GNUstep 2.0 ABI. The exact Apple target ABI and the exact libobjc2 build configuration must be identified before any binary interoperability claim.

### 3. Runtime capabilities must be checked in the installed binary

libobjc2's `objc/capabilities.h` defines feature identifiers including ARC, associated references, non-fragile ivars, properties, and exception support. The header explicitly warns that a capability macro being present at compile time does not prove the installed runtime implements the feature. Some capabilities are optional build-time choices; `objc_test_capability()` is the documented runtime check.

Apple documents weak-reference operations such as `objc_loadWeak` and `objc_storeWeak`, along with weak-ivar layout APIs. libobjc2 documents ARC and weak-reference support as capabilities, but the existence of matching declarations alone does not prove matching lifetime, zeroing, synchronization, or failure behavior.

**Assessment:** a future candidate-runtime probe must record runtime capability results, not merely whether a header compiles. ARC and weak-reference behavior require focused behavioral validation before any equivalence claim.

### 4. Windows header configuration can change ABI-relevant types

At the pinned Apple objc4-951.1 public header, the macOS target path selects `signed char BOOL` (unless the compiler's `__OBJC_BOOL_IS_BOOL` setting overrides the selection). At the pinned libobjc2 revision, `objc/runtime.h` defines `BOOL` as `signed char` when `STRICT_APPLE_COMPATIBILITY` is enabled. Otherwise, its Windows branch defines `BOOL` as `int`, while the ordinary non-Windows branch uses `unsigned char`.

**Assessment:** the selected compatibility macros and target headers are part of the binary interface. A Windows build using default libobjc2 header settings therefore selects a different `BOOL` base type from the normal Apple macOS header path. The strict-compatibility switch can align this particular typedef, but it does not establish overall ABI compatibility; this is one concrete configuration that must be explicit and tested.

### 5. Public metadata APIs are not permission to depend on private class layouts

Apple documents types such as `Class`, `Method`, and `Ivar` as opaque runtime representations. libobjc2 has its own ABI variants and implementation-specific metadata structures and flags.

**Assessment:** the XB9-10 reflection probe validates selected public operations only. It must not be extended by assuming that GNUstep's internal class structures can be substituted for Apple's private runtime structures. The compatibility boundary is the documented public contract plus the exact binary ABI, not a guessed byte-for-byte layout.

### 6. Associated references and Blocks are separate compatibility dimensions

Apple's runtime reference includes associated-object operations and block-backed method implementation helpers. libobjc2 documents associated-reference support as a runtime capability and exports Blocks runtime interfaces such as `_Block_copy` and `_Block_release`.

**Assessment:** API presence is a useful starting point, but ownership policy, block object layout, lifetime, callbacks, and interaction with ARC still need independent evidence. These must not be collapsed into a single “Objective-C runtime compatible” checkbox.

## Compatibility matrix

| Dimension | Apple public contract | libobjc2 evidence at pinned revision | Current conclusion |
|---|---|---|---|
| Public runtime API | Documented macOS runtime API | Project aims to implement Apple's API; also has non-portable extensions | API overlap; not ABI proof |
| Runtime ABI selection | macOS-specific implementation | GCC, GNUstep 1.9, GNUstep 2.0 | ABI identity not established |
| Message dispatch | `objc_msgSend` family and super/return variants | GNUstep 2.0 uses `objc_msg_lookup_sender`; some `objc_msgSend` entry points are architecture-dependent | High-priority ABI gap |
| ARC / weak references | Public weak load/store and weak-ivar layout APIs | ARC/weak capability identifiers; optional runtime capability checks | Must test installed runtime and behavior |
| Associated objects | Public get/set/remove APIs | Associated-reference capability | API exists; semantic parity unproven |
| BOOL on Windows | Apple objc4-951.1 macOS header selects `signed char` by default | Windows default libobjc2 header branch uses `int`; strict-compatibility branch uses `signed char` | Header configuration must be explicit |
| Class metadata layout | Public types are opaque | libobjc2 has ABI-specific internal representations | Never assume layout equivalence |
| Blocks | Public block-backed IMP APIs | Blocks runtime entry points are declared | Lifetime/ABI parity unproven |

## What this means for XcodeBridge

The source audit identifies a more important obstacle than the XB9-10 reflection probe could reveal: **an Objective-C runtime with similar API names is not automatically a runtime capable of loading Apple-compiled Objective-C code**.

For the current project strategy:

1. Keep GNUstep/libobjc2 as a candidate for compiling or porting source that can target its ABI.
2. Do not treat it as a drop-in runtime for unmodified Apple-built Mach-O components.
3. Record the selected Clang `-fobjc-runtime` value, target triple, compatibility macros, runtime library identity, and runtime capability results for every future GNUstep Windows experiment.
4. Inspect compiler-generated dispatch for a small, explicitly documented set of method signatures before attempting any binary bridge.
5. Keep Apple SDKs, Xcode packages, Apple framework binaries, and private Apple components out of Windows/Linux runners and artifacts.

## Recommended next stage: XB9-12

Build a read-only runtime identity and capability report for the exact GNUstep Windows toolchain candidate, if that toolchain can be provisioned without Apple SDKs or binaries. The report should capture compiler/runtime selection, target triple, relevant preprocessor definitions, loaded runtime identity, and the runtime results for ARC, associated references, non-fragile ivars, and exception capabilities. Add a small assembly/symbol report for normal and superclass message sends.

This next stage should report what the GNUstep runtime actually provides. It should not label the result Apple-compatible without an authorized, controlled Apple-runtime comparison.

## Evidence boundary

This stage is source-level research only. No Apple runtime was executed, no Apple SDK or Xcode package was downloaded, no Apple framework binary was used, and no Apple private metadata was inspected. It does not demonstrate Objective-C ABI compatibility, AppKit/Foundation compatibility, Mach-O execution, or Xcode launch on Windows.

# XB9-2: Objective-C runtime candidate inventory

## Purpose

Evaluate whether the GNUstep Objective-C runtime used by the documented Windows toolchain is a viable source-level runtime candidate, and clearly distinguish it from Apple's macOS Objective-C runtime.

This is a public-documentation inventory. It does not install or execute a runtime, inspect private Apple binaries, or establish binary compatibility.

## Findings

### 1. Windows Objective-C support exists

The GNUstep Windows MSVC toolchain project documents support for Windows x64 and ARM64 using Visual Studio and LLVM/Clang. Its listed runtime is libobjc2 configured with the `gnustep-2.0` runtime. Its documented compile flags include:

- `-fobjc-runtime=gnustep-2.0`
- `GNUSTEP_RUNTIME=1`
- `_NONFRAGILE_ABI=1`

The toolchain links GNUstep Base and `objc.lib`; it also lists libdispatch and other dependencies. The optional GNUstep GUI build is explicitly described by the project as experimental.

Source: https://github.com/gnustep/tools-windows-msvc

### 2. libobjc2 exposes multiple ABIs

The libobjc2 project documents three ABI selections:

- GCC ABI: `-fobjc-runtime=gcc`
- GNUstep 1.9 ABI: `-fobjc-runtime=gnustep-1.9`
- GNUstep 2.0 ABI: `-fobjc-runtime=gnustep-2.0`

The project describes GNUstep 2.0 as its modern ABI, with richer reflection metadata and other implementation characteristics. It also documents support for Objective-C runtime APIs, blocks, synthesized property accessors, associated references, and ARC-related APIs.

Source: https://github.com/gnustep/libobjc2

### 3. API overlap is not ABI identity

libobjc2's API document says that the runtime aims to implement the APIs in Apple's Objective-C Runtime Reference. It also documents GNUstep-specific non-portable APIs and capability checks.

Source: https://github.com/gnustep/libobjc2/blob/master/API

This is meaningful API-level overlap, but it does not establish that code compiled for Apple's runtime uses the same ABI, metadata layout, class representation, dispatch entry points, ownership conventions, or loader integration as code compiled for GNUstep 2.0.

Apple's documentation describes the macOS Objective-C runtime as the runtime library linked by Objective-C applications, implemented in `/usr/lib/libobjc.A.dylib`, and explicitly says that the macOS implementation is unique to Mac platforms. The same documentation notes that other platforms have different implementations with similar APIs.

Source: https://developer.apple.com/documentation/objectivec/objective-c-runtime

### 4. Existing XcodeBridge Objective-C probe is not an Apple-runtime test

The repository's `tests/xb4/objective_c_runtime_probe.m` exercises:

- Objective-C class lookup with `objc_getClass`
- Selector registration with `sel_registerName`
- Instance method lookup with `class_getInstanceMethod`
- Object allocation and message dispatch
- Method metadata lookup through `method_getName` and `sel_getName`

The test does not assert the runtime vendor, ABI selection, object/class metadata layout, or Apple-specific runtime behavior. Its result must therefore be described as a successful Objective-C runtime API smoke test on the exact CI toolchain used, not as Apple Objective-C runtime compatibility.

## Compatibility matrix

| Dimension | GNUstep/libobjc2 evidence | Apple compatibility status |
|---|---|---|
| Objective-C language compilation on Windows | Documented by GNUstep Windows toolchain | Source-level capability only |
| Runtime API surface | libobjc2 aims to implement Apple's documented runtime APIs | API overlap; per-API behavior still needs testing |
| Runtime ABI selection | GCC, GNUstep 1.9, GNUstep 2.0 are documented | No evidence that GNUstep 2.0 equals Apple's ABI |
| Class and method metadata | Runtime reflection APIs are documented | Binary metadata/layout parity unproven |
| Message dispatch | Runtime APIs and Clang runtime selection documented | Apple dispatch ABI parity unproven |
| ARC / associated references / blocks | Feature support documented by libobjc2 | Exact Apple semantics and binary interoperability unproven |
| Windows deployment | Windows x64/ARM64 toolchain documented | Does not provide Apple's macOS runtime |
| AppKit | Optional GNUstep GUI; documented as experimental | Not evidence of Xcode GUI compatibility |

## What this means for XcodeBridge

There are two materially different possible strategies:

1. **Source-porting strategy:** compile compatible Objective-C source for the GNUstep runtime and replace or adapt framework APIs. This requires source access and substantial framework-level work; it does not run an unmodified Apple-compiled binary.
2. **Apple-binary compatibility strategy:** load Apple-compiled Mach-O components against an ABI-compatible runtime and the required Apple framework/system services. The documented GNUstep Windows toolchain does not demonstrate this.

Xcode is a macOS application with dependencies on Apple frameworks and system services. The current evidence does not show that GNUstep/libobjc2 can load or execute Xcode's Apple-built components.

## Next bounded experiments

### XB9-2a — runtime configuration and symbol inventory

For the exact GNUstep Windows toolchain release selected for evaluation:

- Record release/tag and source revision.
- Capture compiler runtime selection and preprocessor definitions from its documented build configuration.
- Inventory public runtime headers and exported symbols from the candidate package, if a permitted Windows environment is available.
- Separate Apple-documented API names from GNUstep-only extensions.
- Record the runtime capability API and any optional features.
- Do not infer ABI identity from symbol-name overlap.

### XB9-2b — strengthen the existing smoke probe

If a Windows runner can use the official GNUstep toolchain without introducing Apple SDKs or Apple binaries:

- Add explicit reporting of compiler version, target triple, runtime selection flags, runtime library identity, and available capability checks.
- Exercise a bounded set of public runtime operations: class registration/lookup, selector lookup, method type encoding, instance-variable metadata, protocol metadata, associated references, and ARC object lifetime.
- Label results as GNUstep runtime behavior.
- Keep any Darwin comparison on an authorized Apple-hosted environment and use the same source where possible.
- Do not compare private implementation structures or claim parity from a small API sample.

### XB9-3 — AppKit contract inventory

Independently inventory the AppKit contracts required by a minimal application lifecycle, including NSApplication, NSWindow, NSView, NSResponder, NSEvent, first responder, key-view loop, actions/menus, text input, and drawing. GNUstep GUI's experimental status must remain visible in every assessment.

## Constraints and non-claims

- No Apple SDK, Xcode, Apple framework binary, or private Apple component is downloaded, copied, cached, installed, or used.
- No Apple runtime implementation or private metadata layout is inferred.
- No GNUstep runtime is described as a drop-in replacement for Apple's runtime.
- No AppKit or Xcode launch compatibility is claimed.
- The findings are based on public project documentation and apply to the documented toolchain/runtime configurations, not every possible build.

## References

- GNUstep Windows MSVC toolchain: https://github.com/gnustep/tools-windows-msvc
- GNUstep libobjc2: https://github.com/gnustep/libobjc2
- GNUstep libobjc2 API notes: https://github.com/gnustep/libobjc2/blob/master/API
- Apple Objective-C Runtime: https://developer.apple.com/documentation/objectivec/objective-c-runtime

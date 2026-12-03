# XB4-1: Foundation and Runtime API Probe Plan

## Status

- Stage: XB4-1 design completed; implementation and Windows CI probes pending
- Branch: `xb3/macho-parser`
- Purpose: Define a small, reproducible source/API compatibility experiment before attempting any framework-scale work.
- Non-goal: This plan does not load Apple frameworks, execute Apple-built binaries, or establish Xcode compatibility.

## Confirmed platform evidence

1. The GNUstep Windows MSVC toolchain documents native Windows x64 and ARM64 builds using Visual Studio tools and LLVM/Clang. Its component list includes GNUstep Base (Foundation), GNUstep CoreBase (CoreFoundation), libobjc2, and libdispatch. The same project marks its optional GNUstep GUI/AppKit support experimental.
2. Swift's Foundation project separates shared Swift Foundation modules from Corelibs Foundation. Corelibs provides compatibility APIs for platforms without an Objective-C runtime; the project explicitly describes compatibility as best-effort because these implementations differ from Apple's Objective-C implementations. Its Windows standalone build requires additional native dependencies.
3. GNUstep libobjc2 documents the `gnustep-2.0` ABI as a distinct modern runtime ABI. Its release notes state that mixing libraries built with the older and new ABIs is unsupported. This is not evidence of binary compatibility with Apple's Objective-C runtime.
4. GNUstep CoreBase publishes CoreFoundation-style headers, including CFString APIs and a documented GNUstep-side CFString/NSString toll-free bridge. This only documents behavior within that implementation; it does not prove Apple's CoreFoundation ABI compatibility.
5. GNUstep GUI documentation describes a front-end/back-end architecture, including a Win32/GDI backend. A working backend does not make GNUstep GUI identical to Apple's AppKit, and the Windows toolchain still labels its optional GUI build experimental.

## Probe strategy

The first implementation should be deliberately narrow and should compile and run only source code built for the Windows GNUstep toolchain. It must not use prebuilt Apple object files, Apple frameworks, private APIs, or binaries extracted from Xcode.

### Probe A: Foundation-level behavior

Use the Windows GNUstep MSVC toolchain to compile a small Objective-C program that exercises:

- NSString creation, UTF-8 conversion, equality, and length
- NSArray creation, indexing, and enumeration
- NSDictionary creation and key lookup
- NSData byte storage and length
- NSAutoreleasePool or the documented ARC path used by the toolchain
- NSError creation and basic error propagation

Record compiler version, runtime ABI flag, toolchain release, architecture, exit code, and output. Do not infer untested methods from a successful import or link.

### Probe B: CoreFoundation-level behavior

Build a separate C program against GNUstep CoreBase and test:

- CFStringCreateWithCString / CFStringGetCString
- CFArrayCreate / CFArrayGetCount / CFArrayGetValueAtIndex
- CFDictionaryCreate / CFDictionaryGetValue
- CFDataCreate / CFDataGetLength
- CFRelease and ownership behavior for each object

The probe should use only public headers and symbols present in the exact tested release. Before compiling, record header declarations and library exports. Do not assume that a similarly named API has identical Apple behavior.

### Probe C: Objective-C runtime contract

Use a separate source-built executable to inspect:

- class and selector lookup
- method lookup and invocation for a small locally defined class
- property metadata
- protocol metadata
- associated-object APIs, if present in the tested build
- ARC retain/release behavior

Record the selected runtime ABI and test each behavior independently. Do not mix objects or libraries built for different Objective-C runtime ABIs.

### Probe D: Swift Foundation on Windows

Build a minimal Swift program using only the installed Windows Swift toolchain and Foundation APIs documented for Windows. Test URL, Data, JSONDecoder, Locale, and Calendar independently. Record the Swift compiler/toolchain version and whether the build uses the toolchain-provided Foundation modules or a separately built Corelibs Foundation.

This probe is separate from Objective-C Foundation and does not establish bridging compatibility between Swift Corelibs Foundation and GNUstep Base.

## Result classification

Every API tested must receive one of these statuses:

- `build-and-run`: source compiled, linked, and executed successfully on Windows.
- `compile-only`: source compiled but no runtime result was obtained.
- `missing-header`: public header or declaration was not available.
- `missing-symbol`: declaration existed but the required link symbol was absent.
- `behavior-mismatch`: the program ran but produced behavior different from the documented expected result.
- `not-tested`: no reproducible test has been run.

A successful probe is evidence only for that exact API, toolchain release, architecture, and test case.

## Required evidence per probe

- Repository commit and exact source file
- Windows version and architecture
- GNUstep toolchain release / Swift toolchain version
- Clang or Swift compiler version
- Objective-C runtime ABI flag, when applicable
- Build command and full build output
- Program exit code and output
- Header declaration and exported symbol evidence
- Known limitations and untested cases

## Acceptance criteria for XB4-1

- [ ] Add isolated Objective-C Foundation, CoreBase, and runtime probe sources.
- [ ] Add a separate Swift Foundation probe.
- [ ] Run the Objective-C probes on a Windows x64 GitHub Actions runner with the documented GNUstep prebuilt toolchain.
- [ ] Run the Swift probe on a Windows runner with a supported Swift toolchain.
- [ ] Publish per-API results without extrapolating from a single successful API.
- [ ] Keep GUI/AppKit and CoreGraphics outside this first probe set.

## References

- GNUstep Windows MSVC toolchain: https://github.com/gnustep/tools-windows-msvc
- GNUstep Windows installation guide: https://developer.gnustep.org/Guides/Setup/Windows/installing-windows-msvc.html
- Swift Corelibs Foundation: https://github.com/swiftlang/swift-corelibs-foundation
- Swift source-code overview: https://www.swift.org/documentation/source-code/
- GNUstep libobjc2: https://github.com/gnustep/libobjc2
- GNUstep CoreBase CFString header: https://github.com/gnustep/libs-corebase/blob/master/Headers/CoreFoundation/CFString.h
- GNUstep AppKit architecture: https://wwwmain.gnustep.org/resources/documentation/Developer/Gui/ProgrammingManual/AppKit/Introduction.html

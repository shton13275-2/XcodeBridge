# XB4-1: Foundation and Runtime API Probe Plan

## Status

- Stage: GNUstep Foundation, CoreBase, Objective-C runtime, and Swift Foundation probes all compiled, linked, and ran successfully on Windows x64 in CI run `47012468874`.
- Branch: `xb3/macho-parser`
- Purpose: Build and run small, reproducible source/API compatibility tests on native Windows runners.
- Non-goal: These tests do not load Apple frameworks, execute Apple-built binaries, or establish Xcode compatibility.

## Confirmed platform evidence

1. The GNUstep Windows MSVC toolchain documents native Windows x64 and ARM64 builds using Visual Studio tools and LLVM/Clang. Its component list includes GNUstep Base (Foundation), GNUstep CoreBase (CoreFoundation), libobjc2, and libdispatch. The optional GNUstep GUI/AppKit support is experimental.
2. The GNUstep installation guide documents a prebuilt x64 release archive named `GNUstep-Windows-MSVC-x64.zip`, a directory layout containing `include`, `lib`, and `bin`, and use of Clang 16 or later.
3. The GNUstep toolchain README documents the `gnustep-2.0` Objective-C runtime flag and the `clang-cl` compile/link arguments used by the Windows probe workflow.
4. Swift.org publishes a native Windows toolchain and Windows installation instructions. The probe workflow currently requests Swift 6.4.3 and runs on a Windows GitHub Actions runner.
5. Swift Corelibs Foundation describes its compatibility APIs as best-effort because these implementations differ from Apple's Objective-C implementations.

## Implemented probe sources

| Probe | Source | Coverage | CI status |
|---|---|---|---|
| GNUstep Foundation | `tests/xb4/foundation_probe.m` | NSString UTF-8 creation/equality/length, NSArray creation/indexing, NSDictionary lookup, NSData bytes/length, NSError domain/code | `build-and-run` (run 47004828291; `FOUNDATION_PROBE_OK`) |
| CoreBase | `tests/xb4/corefoundation_probe.c` | CFString create/read, CFArray create/count/index, CFRelease | `build-and-run` (run 47004828291; `COREFOUNDATION_PROBE_OK`) |
| Objective-C runtime | `tests/xb4/objective_c_runtime_probe.m` | Local class lookup, selector registration, method lookup/dispatch, method metadata | `build-and-run` (run 47004828291; `OBJC_RUNTIME_PROBE_OK`, result 42) |
| Swift Foundation | `tests/xb4/swift_foundation_probe.swift` | URL, Data, JSONDecoder, Locale, Calendar | `build-and-run` (run `47012468874`; `SWIFT_FOUNDATION_PROBE_OK`) |

These are narrow smoke tests. A passing result applies only to the tested APIs, exact toolchain versions, Windows runner architecture, and tested behavior. In CI run `47012468874`, the GNUstep Foundation, Objective-C runtime, and CoreBase probes all compiled, linked, and ran successfully. The Swift Foundation job also completed successfully: the official Swift 6.4.3 installer SHA-256 was verified; Swift and Windows SDK discovery succeeded; and the runtime path filter retained the existing `Toolchains\\6.4.3+Asserts\\usr\\bin` and `Runtimes\\6.4.3\\usr\\bin` directories while skipping the absent optional `Toolchains\\6.4.3+Asserts\\usr\\lib\\swift\\windows` directory. The probe then compiled and linked, `dumpbin /dependents` completed, and the executable ran successfully. The log contains `SWIFT_FOUNDATION_PROBE_OK` and the values `URL.host=example.com`, `JSON.value=42`, `Locale.id=en_US`, and `Calendar.year=1970`. This confirms the tested Swift Foundation APIs on this exact Windows x64 runner/toolchain configuration; it does not establish Apple Foundation ABI compatibility, broad Foundation coverage, or Xcode compatibility.
## Windows CI workflow

Workflow: `.github/workflows/xb4-windows-api-probes.yml`

- GNUstep job: Windows x64 runner, Visual Studio developer environment, LLVM/Clang, and GNUstep MSVC prebuilt release `release-20250219`.
- Swift job: Windows x64 runner, initialized Visual Studio x64 developer environment, and Swift.org toolchain version `6.4.3`. The job discovers the installed Swift `Windows.sdk`, sets `SDKROOT`, and passes the discovered SDK explicitly with `-sdk`. It filters `swiftc -print-target-info` runtime paths to existing directories, adds those directories to `PATH`, records `dumpbin /dependents`, and inventories DLLs before execution.
- The GNUstep workflow compiles Objective-C source with `-fobjc-runtime=gnustep-2.0`, links against the documented GNUstep import libraries, copies runtime DLLs beside the executables, and executes the probes.
- The Swift workflow compiles, links, and attempts to run a standalone Windows Swift executable. SDK discovery and runtime DLL search paths are derived from the installed compiler output rather than assumed installation paths. Absent optional runtime paths reported by the compiler are logged and skipped; at least one existing runtime path is required. The updated path-filter behavior still needs a fresh CI run.
- Both jobs upload build evidence even when a probe fails.
- CI run `47012468874`: both Windows jobs completed with `success`; the Swift job emitted `SWIFT_FOUNDATION_PROBE_OK`.

The GNUstep toolchain release is pinned by tag to avoid silently changing the native runtime under test. Swift installation is pinned to the official Swift 6.4.3 Windows x64 installer URL and its expected SHA-256; the workflow verifies the downloaded installer hash before running the installer. The workflow logs compiler/toolchain version output; do not treat a successful install step as a successful API probe. The direct-installer workflow revision still requires a CI run to validate the complete installation and SDK-discovery path.

## Result classification

Every API tested must receive one of these statuses:

- `build-and-run`: source compiled, linked, and executed successfully on Windows.
- `compile-only`: source compiled but no runtime result was obtained.
- `missing-header`: public header or declaration was not available.
- `missing-symbol`: declaration existed but the required link symbol was absent.
- `behavior-mismatch`: the program ran but produced behavior different from the documented expected result.
- `not-tested`: no reproducible test has been run.

A failed CI step must be investigated before assigning a final status. Do not convert a build failure into an API incompatibility claim without inspecting the compiler/linker diagnostic and checking whether the workflow setup itself was correct.

## Required evidence per probe

- Repository commit and exact source file
- Windows runner image and architecture
- GNUstep release tag / Swift toolchain version
- Clang or Swift compiler version
- Objective-C runtime ABI flag, when applicable
- Build command and full build output
- Program exit code and output
- Header declaration and exported symbol evidence
- Known limitations and untested cases

## Acceptance criteria for XB4-1

- [x] Add isolated Objective-C Foundation, CoreBase, and Objective-C runtime probe sources.
- [x] Add a separate Swift Foundation probe.
- [x] Add a Windows x64 GitHub Actions workflow using a directly downloaded, SHA-256-verified official Swift installer and documented build steps.
- [x] Run the Objective-C runtime probe with separate dispatch and selector-metadata checks.
- [x] Run the CoreBase probe and record compile/link/runtime output.
- [x] Validate official Swift installer, SHA-256 verification, Swift executable discovery, Windows SDK discovery, and explicit SDK selection.
- [x] Validate runtime path filtering and run the Swift Foundation probe; CI run `47012468874` emitted `SWIFT_FOUNDATION_PROBE_OK`.
- [ ] Publish per-API results without extrapolating from a single successful API.
- [ ] Keep GUI/AppKit and CoreGraphics outside this first probe set.

## Known boundaries

- GNUstep's `gnustep-2.0` runtime is not demonstrated to be ABI-compatible with Apple's Objective-C runtime.
- GNUstep Base and CoreBase are not assumed to be drop-in binary replacements for Apple's Foundation/CoreFoundation.
- The Swift Foundation probe does not test bridging between Swift Corelibs Foundation and GNUstep Base.
- No Apple SDK, Xcode binary, Apple framework binary, private API, or prebuilt Apple object file is used by these probes.
- No Xcode GUI, AppKit, CoreGraphics/Quartz, Darwin services, Mach IPC, dyld, or Mach-O execution is tested.

## References

- GNUstep Windows MSVC toolchain: https://github.com/gnustep/tools-windows-msvc
- GNUstep Windows installation guide: https://developer.gnustep.org/Guides/Setup/Windows/installing-windows-msvc.html
- GNUstep Windows MSVC build guide: https://developer.gnustep.org/Guides/Setup/Windows/building-windows-msvc.html
- GNUstep Windows MSYS2 usage guide: https://developer.gnustep.org/Guides/Setup/Windows/using-windows-msvc-msys2.html
- GNUstep Windows release: https://github.com/gnustep/tools-windows-msvc/releases/tag/release-20250219
- Swift Windows installation: https://www.swift.org/install/windows/
- Swift Corelibs Foundation: https://github.com/swiftlang/swift-corelibs-foundation
- Swift source-code overview: https://www.swift.org/documentation/source-code/

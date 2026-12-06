# XB9-13: Windows Mach-O runtime compatibility gap map

## Purpose

Compare the current XcodeBridge implementation with the documented implementation boundaries of Wintosh, Darling, and Morpheus. The goal is to identify the next missing runtime layer that must be built and tested for genuine Apple-binary compatibility on Windows.

This is a source/documentation comparison. The referenced projects were inspected at pinned commits, but their code was not built or executed as part of this stage. No third-party source is copied into XcodeBridge.

## Pinned reference snapshots

| Project | Inspected revision | Host / target direction | Relevant boundary |
|---|---|---|---|
| Wintosh | `eaeecf1f550a45cf88e936c02ca4501a64f21a9c` | Native Windows host for selected Darwin/macOS userspace behavior | Closest architectural match |
| Darling | `7b98be06197ef829d014245fda38714ffc9983c1` | Linux host, macOS userspace compatibility | Mach IPC, Darwin services, framework layering |
| Morpheus | `9915957bd64e0bae8aa44bdad7b3454c84e7b883` | Linux ARM64 host for macOS ARM64 applications | Mach-O/dyld, ABI bridge, Objective-C runtime |

The revision-pinned source links below prevent a later upstream default-branch change from silently changing the comparison.

## XcodeBridge baseline

The following are the current repository evidence boundaries:

- `src/xcodebridge/macho.py` parses Mach-O metadata and supports static inspection. It is not a process loader.
- XB3-D provides a static dependency inventory for explicitly supplied Mach-O files, including architecture-aware resolution, ambiguity reporting, FAT slice matching, and cycle detection.
- XB7-1 verifies that Windows `CreateProcessW` rejects a tiny Darwin Mach-O fixture with `ERROR_BAD_EXE_FORMAT (193)`, while a PE control executable runs. It does not test a custom loader.
- XB7-7 and XB7-8 show that the tested host Clang toolchains can generate Mach-O objects and link a minimal no-SDK Darwin dylib. They do not map or execute those outputs on Windows.
- XB4/XB9 Objective-C probes use GNUstep/libobjc2, not Apple's runtime.
- XB5 compares a bounded set of Swift ABI behaviors and assembly cases; it does not establish full Swift runtime compatibility.
- XB4/XB8 Windows UI work validates project-owned Win32/Cairo models, not Apple AppKit or CoreGraphics.
- No XcodeBridge implementation currently demonstrates a Windows-native Mach-O process loader, dyld-compatible dependency loading, Darwin service layer, or actual Xcode launch.

Primary repository evidence:
- `src/xcodebridge/macho.py`
- `docs/architecture/xb7-native-loader-boundary.md`
- `docs/architecture/xb7-darwin-link-probe.md`
- `docs/architecture/xb9-apple-runtime-contract-diff.md`
- `docs/architecture/xb9-appkit-objc-compatibility-gap.md`

## Reference project findings

### Wintosh — closest Windows architecture

Pinned source:
- [Repository snapshot](https://github.com/tarekwasfy01/Wintosh/tree/eaeecf1f550a45cf88e936c02ca4501a64f21a9c)
- [Mach-O/dyld loader documentation](https://github.com/tarekwasfy01/Wintosh/blob/eaeecf1f550a45cf88e936c02ca4501a64f21a9c/wintosh-windows/loader/README.md)
- [Windows runtime documentation](https://github.com/tarekwasfy01/Wintosh/blob/eaeecf1f550a45cf88e936c02ca4501a64f21a9c/wintosh-windows/runtime/README.md)
- [ABI primitives](https://github.com/tarekwasfy01/Wintosh/blob/eaeecf1f550a45cf88e936c02ca4501a64f21a9c/wintosh-windows/abi/README.md)
- [Mach IPC design](https://github.com/tarekwasfy01/Wintosh/blob/eaeecf1f550a45cf88e936c02ca4501a64f21a9c/docs/MACH-IPC-WINDOWS-DESIGN.md)
- [Current status and limits](https://github.com/tarekwasfy01/Wintosh/blob/eaeecf1f550a45cf88e936c02ca4501a64f21a9c/docs/STATUS.md)

The inspected Wintosh loader documentation describes:
- Mach-O segment mapping, image slides, rebases, classic bind streams, chained imports/fixups, exports tries, re-exports, and dylib dependency graphs.
- Two-level namespace and library-ordinal-aware symbol resolution, weak-symbol handling, and inherited `LC_RPATH` context.
- Classic x86_64 lazy binding through a stub-helper trampoline, with a first-call resolver path.
- Dynamic image operations including `dlopen`, `dlsym`, and `dlclose`.
- Image-query support for loaded guest images.

The runtime documentation describes:
- A Windows process runner for compatible x86_64 Mach-O images.
- An optional ARM64 guest path on x64 Windows using Dynarmic.
- Selected ARM64 guest-to-guest calls, Objective-C dispatch ABI shapes, initializers, `+load`, `+initialize`, dynamic image registration, and termination callbacks.
- Bounded i386 hand-built fixtures that enter a Mach-O image and return known exit values.

The ABI documentation describes Windows-side adapters for selected Mach ports/VM, Objective-C metadata, TLS/TLV, and libdispatch behavior. The project also contains Foundation, CoreFoundation, CoreGraphics, and AppKit compatibility code.

These are Wintosh's own documented capabilities and fixture claims at the pinned revision. They are not independent proof that arbitrary macOS applications or Xcode work. Its documentation explicitly retains known gaps in dyld edge cases, callbacks, ABI shapes, services, and broad app compatibility.

### Darling — Darwin service architecture

Pinned source:
- [Repository snapshot](https://github.com/darlinghq/darling/tree/7b98be06197ef829d014245fda38714ffc9983c1)
- [README and architecture overview](https://github.com/darlinghq/darling/blob/7b98be06197ef829d014245fda38714ffc9983c1/README.md)

Darling is a Linux-hosted runtime made from a Mach-O loader, a userspace kernel server (`darlingserver`), Mach IPC/POSIX/Darwin syscall interfaces, and framework reimplementations including Foundation, AppKit, CoreAudio, and CoreFoundation.

This is useful as a reference for separating the loader from OS services and framework implementations. It is not a native Windows implementation. Darling's README also explicitly says that Xcode itself does not run there; its Xcode package example is about using a bundled command-line toolchain, not launching the Xcode IDE.

### Morpheus — loader and ABI architecture

Pinned source:
- [Repository snapshot](https://github.com/johndpope/morpheus/tree/9915957bd64e0bae8aa44bdad7b3454c84e7b883)
- [dyld loader](https://github.com/johndpope/morpheus/blob/9915957bd64e0bae8aa44bdad7b3454c84e7b883/crates/morpheus-loader/src/dyld.rs)
- [Mach-O bind opcodes](https://github.com/johndpope/morpheus/blob/9915957bd64e0bae8aa44bdad7b3454c84e7b883/crates/morpheus-macho/src/bind_opcodes.rs)
- [Chained fixups](https://github.com/johndpope/morpheus/blob/9915957bd64e0bae8aa44bdad7b3454c84e7b883/crates/morpheus-macho/src/chained_fixups.rs)
- [Objective-C message dispatch](https://github.com/johndpope/morpheus/blob/9915957bd64e0bae8aa44bdad7b3454c84e7b883/darwin-libs/libmorpheusobjc/src/msgsend.s)

Morpheus documents an experimental Linux ARM64 runtime for unmodified macOS ARM64 applications, including an Xcode-built AppKit application opening a window. It separates a Mach-O/dyld loader, Darwin-side ABI libraries and framework overlays, and a Linux host service layer.

This is useful for loader decomposition, fixup parsing, path resolution, and a narrow Darwin-to-host ABI bridge. It is not Windows-native and does not demonstrate running the Xcode IDE.

## Compatibility gap matrix

Status meanings:
- **Present:** implementation or test exists in XcodeBridge for the stated narrow purpose.
- **Partial:** some relevant analysis or candidate behavior exists, but the runtime contract is not implemented end-to-end.
- **Missing:** no implementation is present in the inspected XcodeBridge tree.
- **Unproven:** declarations or adjacent tests exist, but the required Apple-compatible behavior has not been demonstrated.

| Required layer | XcodeBridge status | Closest reference | Next evidence needed |
|---|---|---|---|
| Mach-O parsing | Present for static inspection | Wintosh / Morpheus | Reuse parser facts in a loader without confusing parse success with load success |
| Segment mapping and memory protections | Missing as a guest process loader | Wintosh / Morpheus | Controlled `VirtualAlloc` mapping test with bounds and protection checks |
| Rebases and relocations | Partial static format inventory; runtime application missing | Wintosh / Morpheus | One relocation-free fixture first, then a single explicit rebase fixture |
| Symbol binding and exports | Static dependency inventory only | Wintosh / Morpheus | Resolve one known local symbol in a controlled fixture |
| Chained fixups | Format research only; no Windows runtime application | Wintosh / Morpheus | Parser-level fixture validation, then bounded in-memory fixup |
| Dylib graph / install names / `@rpath` | Static dependency classification | Wintosh / Morpheus | Resolve a tiny private dependency graph without system frameworks |
| Entry point / startup ABI | Native loader rejection test only | Wintosh | Call a controlled no-import Mach-O entry and verify a known return value |
| Initializers / terminators | Missing guest runtime execution | Wintosh | Ordered constructor/terminator fixture |
| `dlopen` / `dlsym` / `dlclose` | Missing | Wintosh / Morpheus | Dynamic image lifecycle fixture after static startup works |
| Objective-C runtime | GNUstep source/runtime probes only | Wintosh / Morpheus | Keep Apple ABI distinct; validate selected dispatch and metadata cases |
| Swift runtime | Bounded ABI probes | Morpheus | Runtime dependency inventory and actual guest entry remain unproven |
| Mach IPC / ports / VM | Missing Windows Darwin service layer | Wintosh / Darling | Minimal port rights/message lifecycle model with explicit ownership tests |
| Foundation / CoreFoundation | GNUstep candidate probes and host boundary research | Wintosh / Darling / Morpheus | Enumerate APIs required by the next test app and test the selected implementation |
| AppKit / GUI services | Project-owned Win32/Cairo model; GNUstep AppKit tests | Wintosh / Darling / Morpheus | Separate native window/input service requirements from API surface |
| Actual Xcode IDE | Not demonstrated | None of these references demonstrates it on Windows | End-to-end Xcode launch and a real development workflow |

## Priority order

The evidence supports this order; it avoids spending more time on generic GUI simulations while the guest executable loader is absent.

1. **Windows guest-image mapping and entry:** prove one tiny x86_64 Mach-O image with no imports can be mapped and entered by a project-owned Windows runner. This is the first missing end-to-end loader capability.
2. **Relocation and local symbol fixture:** add only the smallest next required format case after the no-import entry works.
3. **Private dylib dependency graph:** test install-name and runpath resolution without Apple system frameworks.
4. **Initializers and dynamic loading:** prove startup order and controlled image lifecycle.
5. **Darwin ABI/runtime:** add guest-to-host and host-to-guest call bridges, then Objective-C/Swift cases.
6. **Mach IPC and system services:** implement only services required by the next chosen guest fixture.
7. **Framework and GUI integration:** Foundation/CoreFoundation first, then the AppKit contracts required by a small application.

### Proposed next stage: XB9-14

Create a Windows-only controlled loader feasibility spike with these strict limits:

- Input is a synthetic or CI-built x86_64 Darwin Mach-O executable containing one executable segment and no imported symbols, dylibs, Objective-C metadata, or Apple frameworks.
- Validate the Mach-O header, load commands, segment file/VM ranges, entry-point location, and integer-overflow/bounds constraints before allocating memory.
- Map only the required segment(s) into Windows memory, apply final page protections, and call the entry using a zero-argument function signature whose return convention is safe for this fixture.
- The guest entry returns a fixed sentinel value (42); the Windows runner reports the image architecture, mapping checks, entry address, and return value.
- A malformed fixture and a wrong-architecture fixture must be rejected before guest code executes.
- No general dyld, Apple ABI, Foundation, AppKit, Mach IPC, or Xcode compatibility claim is made by this spike.

This is a feasibility test for the first missing loader layer, not an attempt to copy Wintosh's implementation. The source should be independently implemented against public Mach-O format definitions and covered by bounds/negative tests.

## License and provenance gate

No Wintosh, Darling, or Morpheus source has been copied into XcodeBridge in this stage.

- Wintosh's `LICENSE-WINTOSH-ORIGINAL-MIT.txt` applies only to code explicitly identified as Wintosh-original. The same repository separately identifies Darling-derived GPL-3.0 code and other third-party components. Its external-component review documents unresolved provenance/license reviews for many imported components. The top-level MIT notice must not be treated as a blanket license for the whole tree.
- Darling's repository is GPL-3.0, with individual submodules potentially carrying different licenses.
- Morpheus's top-level license is Apache-2.0; individual vendored dependencies and NOTICE requirements still need to be retained and reviewed.

For XcodeBridge, the safe current action is to use these projects as architectural and test-design references only. Any future source reuse requires file-level provenance, the exact applicable license/notice, compatibility with XcodeBridge's distribution model, and review before copying.

## Validation boundary

This stage records a pinned source comparison and a prioritized engineering plan. It does not build or run any of the three reference projects, does not install Apple SDKs or Xcode, and does not demonstrate a custom Windows Mach-O loader. XB9-14 must be judged only by its own Windows runner logs, positive/negative fixtures, and uploaded evidence.

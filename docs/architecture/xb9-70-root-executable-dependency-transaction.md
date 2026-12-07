# XB9-70: Map a root MH_EXECUTE with its dependency transaction

## Goal

Connect the existing bounded x86_64 root executable mapper to the already
working recursive dependency discovery and MH_DYLIB mapping/binding pipeline.
Previously the two pieces were demonstrated independently: a no-import
synthetic MH_EXECUTE could be mapped and entered, while a discovered graph of
dylibs could be mapped and bound without its root executable.

## Application API

The new application layer accepts one immutable
`xb_macho_runtime_discovery_result` and owns:
- The root `MH_EXECUTE` mapping from the existing `macho_loader_core`.
- Every non-root `MH_DYLIB` mapping and the result of the existing
  dependency-ordered map/bind transaction.

Before allocating the root, the layer re-reads the selected x86_64 root slice,
checks its size against the discovery snapshot, and compares the root's
ordered dylib load commands and `LC_RPATH` strings with the discovery result.
The root is then passed to the existing strict executable mapper. Only after
that succeeds are non-root images passed to
`xb_macho_map_discovered_dylib_images`. Success requires every discovered
dylib to have reached `BOUND`.

The API exposes the root's mapped `LC_MAIN` address but does not invoke it.
A caller controls entry separately, after the dependency transaction succeeds.
Root and dylib mappings have an explicit release API; a failed `VirtualFree`
preserves the resource handle so cleanup can be retried.

## Root executable subset

This stage still reuses the deliberately narrow XB9-17 executable loader:
- x86_64 64-bit little-endian `MH_EXECUTE`.
- Bounded, sectionless, page-aligned, non-overlapping `LC_SEGMENT_64` ranges.
- One executable `LC_MAIN` entry contained in a file-backed executable
  segment.
- Optional `LC_DYLD_INFO_ONLY` only when it contains the already-supported
  classic pointer-rebase subset.
- Dylib load commands and `LC_RPATH` are structurally validated and compared
  to discovery, but root-image bind streams and chained fixups remain rejected.
- No initializers, terminators, TLV, Objective-C/Swift startup, argv/envp
  construction, Darwin stack ABI, or process services are implemented.

The dependency dylibs use the XB9-69 mapping and bind subset. This does not
claim that the root executable's own imports are resolved.

## Windows fixture

The new fixture generator is a C probe that creates:
- A synthetic root x86_64 `MH_EXECUTE` with one `__TEXT` segment, one
  `LC_MAIN`, one `LC_LOAD_DYLIB`, and an `LC_RPATH` resolving a private
  provider under `Contents/Frameworks`.
- A synthetic provider `MH_DYLIB` with an `LC_ID_DYLIB` and bounded
  `__TEXT`, `__DATA`, and `__LINKEDIT` segments.

The positive case discovers the provider from the root, maps the root,
maps/binds the provider through the dependency transaction, verifies both
mappings exist and the dylib transaction reached `BOUND`, then calls only the
controlled zero-argument fixture entry (`mov eax, 42; ret`) and expects 42.
Negative cases change the root's dependency install name after discovery or
move `LC_MAIN` out of range; both must be rejected without leaving an
application result or retained guest mapping.

## Explicit boundary

This is the first root-plus-dylib mapping composition test, not a general
macOS process loader. The root may declare dependencies, but root symbol
binding, root chained fixups, full dyld two-level namespace operations,
initializers, a Darwin process startup ABI, Mach IPC, Apple system frameworks,
Objective-C/Swift runtime startup, AppKit, and Xcode launch remain unsupported.
All new runtime execution uses a synthetic fixture and is not evidence that
Xcode.app runs on Windows.

# XB9-84: Application-owned import thunk lifetime

## Goal

XB9-83 introduced dynamically generated per-symbol SysV ext80 to Win64
binary64 thunks. Their lifetime was still an external caller responsibility.
XB9-84 attaches those allocations to
`xb_macho_runtime_application_result` and makes application release own
their cleanup.

## API

`xb_macho_map_discovered_application_with_ext80_callbacks` accepts an
explicit array of symbol-name / Win64-callback pairs. The Mach-O import table
does not carry C prototypes, so this API intentionally requires the caller
to opt each imported symbol into this one known signature.

The runtime:
1. Validates the symbol list for duplicate names and registry shape.
2. Creates one thunk for each callback and builds the exact-symbol bridge
   registry from the generated entry-point addresses.
3. Maps the root and its dependencies, then applies both root classic and
   chained import binding through the existing registry path.
4. Transfers all thunk descriptors to the application result on success.
   If mapping returns cleanup-pending, the descriptors transfer together
   with the retained image state so the addresses remain valid.

The regular mapping API and the explicit caller-provided bridge-registry API
remain available and preserve their previous behavior.

## Destruction and retry

`xb_macho_release_discovered_application` first releases dependency images
and the root image. It destroys owned thunk pages only after both image release
operations succeed. If any image release fails, all thunk descriptors remain
owned by the result. If a thunk release fails after the images have been
unmapped, the remaining descriptors are retained for a later cleanup retry;
already released descriptors are zero and safe to destroy again.

The application result is move-only by convention. Copying a live result can
duplicate ownership and must not be used as a cloning mechanism.

## Validation

The Windows 2025 root application fixture now links the Clang-built thunk
manager and SysV gateway objects with the MSVC-built loader probe. It maps a
synthetic root image containing both a classic pointer bind and a chained
import for the same symbol, asks the new API for an owned callback thunk,
and verifies:
- both root import slots contain the generated thunk address (with the
  chained pointer's independent +3 addend);
- the thunk page is committed and PAGE_EXECUTE_READ while the app is live;
- releasing the application clears its mappings and thunk descriptor; and
- `VirtualQuery` reports the thunk page as MEM_FREE after release.

The independent XB9-83 probe continues to execute two generated thunks and
verify that each reaches its own Windows callback.

## Boundaries

This ownership path still supports only SysV AMD64 ext80
`long double(long double)` guest calls to Win64 binary64 `double(double)`
callbacks. Callers must supply exact symbol names and compatible callback
implementations. Generic prototypes, variadic functions, aggregates/vectors,
automatic symbol-prototype inference, exception translation, and full
cross-ABI unwind semantics are not included. Tests use synthetic Mach-O
fixtures; no genuine Xcode binary, Objective-C runtime, or Apple framework is
loaded or executed.

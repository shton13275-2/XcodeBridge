# XB9-88: Application-owned pointer-unary import thunks

## Goal

XB9-87 added a signature-specific SysV AMD64
`uintptr_t(uintptr_t)` -> Microsoft x64 callback thunk manager. XB9-88 adds
the corresponding application mapping API so this signature can use the same
root/dependency import bridge registry and image lifetime as the ext80 bridge.

## API

`xb_macho_map_discovered_application_with_pointer_unary_callbacks` accepts
explicit symbol-name / Win64 callback pairs. For each binding it creates one
pointer-unary thunk, builds a registry entry with
`POINTER_UNARY`, and maps the root application using the common registry.
The XB9-85 dependency path receives the same registry, so a matching symbol
imported by a dependency dylib is redirected to the same generated thunk.

The application result stores pointer-unary descriptors in a separate
`pointer_unary_import_thunks` array. The ext80 descriptor array and API
remain unchanged.

## Ownership and release

On success, generated descriptors transfer to the application result.
On a mapping failure, any successfully created thunks are destroyed; if a
release fails, the remaining descriptors are retained in the result as
cleanup-pending state.

Application release first unmaps dependency images and the root image. Only
after those operations succeed does it destroy ext80 and pointer-unary thunk
pages. A failed thunk release leaves the descriptor available for a later
cleanup retry. The result remains move-only by convention.

## Validation

The root application fixture uses the graph
`MH_EXECUTE -> Provider.dylib -> Core.dylib`:

- root classic and format-6 chained imports of `_root_symbol` point to the
  application-owned pointer-unary thunk (the chained slot retains +3);
- Provider's classic import of the same symbol from Core points to that exact
  same thunk;
- a SysV assembly caller invokes the application-owned thunk and verifies the
  Windows callback result; and
- after root, Provider and Core have been unmapped, the result's pointer thunk
  count is zero and `VirtualQuery` reports MEM_FREE for the thunk page.

## Boundaries

This API owns only the exact `uintptr_t(uintptr_t)` signature added in XB9-87.
It does not infer C prototypes or bridge arbitrary function signatures. Mixed
classic bind-stream plus chained-fixups metadata remains unsupported in a
single bounded dylib image. No genuine Xcode binary, Objective-C runtime, or
Apple framework is loaded or executed.

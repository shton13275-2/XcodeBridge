# XB9-91: Heterogeneous application-owned import thunks

## Goal

Earlier stages added application mapping APIs for ext80 unary and pointer
unary callbacks separately. XB9-89 and XB9-90 added pointer-binary and
pointer-quad thunk managers. XB9-91 adds one application mapping API that can
own a mixed set of these signature-specific thunks in a single result.

## API

`xb_macho_map_discovered_application_with_callbacks` accepts a list of
symbol-name, bridge-signature and typed callback-union bindings. Supported
generated signatures are:

- `EXT80_UNARY_TO_BINARY64_UNARY`: guest SysV ext80
  `long double(long double)` to Win64 binary64 `double(double)`;
- `POINTER_UNARY`: `uintptr_t(uintptr_t)`;
- `POINTER_BINARY`: `uintptr_t(uintptr_t, uintptr_t)`; and
- `POINTER_QUAD`: `uintptr_t(uintptr_t, uintptr_t, uintptr_t, uintptr_t)`.

Every registry entry declares SysV AMD64 as guest ABI and Windows x64 as host
ABI. The API rejects unsupported signatures, duplicate names, invalid
callback pointers, and invalid registry shapes before mapping.

## Ownership

The application result has a common array of owned import thunk records. Each
record contains the common thunk allocation descriptor plus its bridge
signature. This array is separate from the legacy ext80-only and
pointer-unary-only owner arrays, so existing APIs and their fields remain
available.

On mapping success or cleanup-pending, the common descriptors transfer to
the application result. On failure, successfully created pages are destroyed;
if cleanup itself fails, remaining descriptors are retained for retry.
Application release first unmaps all dependency images and the root image,
then destroys the legacy owner arrays and the heterogeneous owner array.

The result remains move-only by convention. The common descriptor layout is
shared by the typed manager aliases; destruction uses the common W^X page
allocator release routine.

## Validation

The synthetic root -> Provider -> Core application test supplies four
bindings in one call: an active pointer-unary `_root_symbol`, plus
ext80-unary, pointer-binary, and pointer-quad symbols not imported by this
fixture.

The probe first verifies that a NULL callback member for a supported signature
is rejected before any thunk is allocated. It then verifies:
- the application owns four records with the expected signature IDs;
- every generated page is committed and PAGE_EXECUTE_READ;
- root classic, root chained (+3), and Provider classic imports point to the
  same generated pointer-unary thunk;
- that pointer-unary entry can still call its Windows callback; and
- after root, Provider and Core are unmapped, the common owner count is zero
  and all four pages are MEM_FREE.

Standalone Windows callback probes continue to exercise the ext80,
pointer-unary, pointer-binary and pointer-quad gateways.

## Boundaries

This stage unifies ownership but does not add new ABI prototypes. It does not
infer C prototypes from Mach-O metadata. Only the four explicit signatures
above have generated thunks; DOUBLE_DOUBLE or any other signature is not
automatically handled by this API. The bounded dylib mapper still rejects
classic bind-stream metadata combined with chained-fixups metadata in one
dylib. No genuine Xcode binary, Objective-C runtime, or Apple framework is
loaded or executed.

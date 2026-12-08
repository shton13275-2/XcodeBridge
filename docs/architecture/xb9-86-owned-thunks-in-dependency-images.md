# XB9-86: Application-owned thunks across dependency images

## Goal

XB9-84 established that the root application result owns generated SysV ext80
to Win64 callback thunks until image teardown. XB9-85 propagated the exact
symbol bridge registry through dependency dylib bind callbacks. XB9-86
validates the complete ownership path using a real generated thunk rather
than a synthetic bridge address.

## Fixture graph

The synthetic graph is:

`MH_EXECUTE -> Provider.dylib -> Core.dylib`

- The root executable imports `_root_symbol` from Provider using both its
  classic pointer bind and its chained import.
- Provider exports `_root_symbol` to the root executable and also imports
  `_root_symbol` from Core using a classic pointer bind.
- Core exports `_root_symbol`.

The application mapper receives one explicit callback binding for
`_root_symbol`. It creates one dynamic thunk and passes the resulting
registry through both dependency mapping and root binding.

## Assertions

While the application is mapped:

- the root classic import slot equals the generated thunk address;
- the root chained import slot equals that address plus its format-6 inline
  pointer addend of +3;
- Provider's own import slot (resolved from Core) equals the exact same thunk
  address; and
- the generated code page remains committed and PAGE_EXECUTE_READ.

After application release:

- Provider and Core mappings are gone;
- the root mapping is gone;
- the owned thunk descriptor is cleared; and
- `VirtualQuery` reports the thunk code page as MEM_FREE.

This proves the app-level callback binding is reused for dependency imports
and the shared thunk is not released before any referencing image is unmapped.

## Boundaries

The test uses one explicit SysV AMD64 ext80
`long double(long double)` guest signature bridged to a Win64 binary64
`double(double)` callback. Provider's dependency import is classic; root
imports exercise classic and chained formats separately. The bounded dylib
mapper still rejects mixing classic bind-stream metadata with chained-fixups
metadata in the same image. The fixture is synthetic: no genuine Xcode binary,
Objective-C runtime, or Apple framework is loaded or executed.

# XB9-59: Partial mapping ownership and transaction rollback

## Problem

The runtime transaction previously required a failed map callback to clean every
partial allocation itself. That rule could not represent a Windows mapper that
fails while changing page protections and is itself unable to release its
reservation. Returning an ordinary map failure would make the coordinator
forget the only handle capable of releasing that reservation.

## Map callback outcomes

The callback contract now has three explicit outcomes:

- `XB_MACHO_RUNTIME_MAP_COMPLETE`: mapping completed and a non-null ownership
  handle is transferred to the transaction.
- `XB_MACHO_RUNTIME_MAP_NO_RESOURCE`: mapping failed and no resource remains;
  the output handle must be null.
- `XB_MACHO_RUNTIME_MAP_PARTIAL`: mapping failed after acquiring a resource;
  the non-null handle is transferred so the coordinator can roll it back.

If a callback returns any non-null handle with a non-COMPLETE outcome, the
coordinator conservatively treats it as a partial resource, even when the
callback's outcome value violates the documented enum. This prevents an
unexpected status code from silently leaking a handle.

## Rollback behavior

When a map operation fails with a partial handle, the transaction adds that
handle to the acquired-resource stack and rolls back in reverse acquisition
order: the failed image's partial resource first, then previously mapped
dependencies. Rollback continues after an individual unmap failure.

`mapped_count` counts completed maps. `partial_map_count` counts failed map
callbacks whose non-null resource handle was returned. In per-image results,
`mapped` means that the transaction still owns a handle that must be released;
`partially_mapped` distinguishes a handle that came from an incomplete map.
`mapped_after_return_count` includes all handles that remain owned after
rollback, including partial mappings.

If `unmap` succeeds, the handle is cleared and `rolled_back` is set. If it
fails, the handle and partial-mapping marker remain in the result, and the
overall status becomes `XB_MACHO_RUNTIME_ROLLBACK_FAILED`. The caller must
retain that result and its handles for diagnosis and another cleanup attempt.

## Windows fixture coverage

The runtime transaction probe now verifies:

- the existing failure-with-no-resource path;
- a partial map whose handle is released before earlier mappings;
- reverse-order rollback continuing after a partial-handle release failure;
- retention of the failed image's handle and partial-mapping marker when
  unmap fails; and
- unchanged dependency-first success mapping and bind ordering.

The tests use opaque fixture handles. They validate transaction ownership
semantics, not an injected Windows `VirtualFree` failure. The real mapper
adapter is a subsequent stage.

## Explicit boundary and next step

This PR does not yet connect `macho_dylib_image_mapper` to the transaction
callbacks. The mapper still accepts only the narrow no-dependency, no-fixup
`MH_DYLIB` subset. It does not resolve imports, apply classic or chained
rebases, resolve symbols, run initializers, initialize the Objective-C runtime,
or execute a real Xcode framework. Synthetic transaction fixtures do not
demonstrate Xcode running on Windows.

The next integration step can now return a mapped-image object as a PARTIAL
handle if the mapper's internal cleanup fails; the coordinator will preserve
ownership and attempt rollback through the normal unmap callback.
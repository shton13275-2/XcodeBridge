# XB9-60: Bounded MH_DYLIB runtime transaction adapter

## Goal

Connect the strict Windows `MH_DYLIB` mapper to the dependency-ordered
runtime transaction without broadening the file format the mapper accepts.

## Per-image context

`xb_macho_dylib_runtime_image` retains the caller-owned file bytes, a
prevalidated value plan, and the mapped-image structure. The preparation
helper parses the image once before transaction startup. The caller must keep
the input bytes alive and immutable for the full transaction and must not
prepare over a context that still owns a mapping.

## Transaction callbacks

The adapter's validation callback reparses each image and compares its plan
and install name with the prepared context. It acquires no guest memory, so
the generic transaction still validates every image before the first map.

The map callback uses `xb_macho_map_validated_dylib_image`. A successful map
transfers the address of the context's mapped-image structure as a COMPLETE
handle. If mapping setup fails and the mapper's immediate `VirtualFree` also
fails, the mapper returns `CLEANUP_FAILED` with the allocation preserved;
the adapter transfers that same structure as a PARTIAL handle. XB9-59's
transaction coordinator then includes it in reverse-order rollback.

The bind callback is intentionally a checked no-op, not a symbol resolver.
The strict mapper currently accepts only `LC_SEGMENT_64` and `LC_ID_DYLIB`,
so accepted images cannot contain dependency declarations, imports, rebases,
chained fixups, exports, or initializers. When that allowlist expands, this
callback must be replaced with actual bind/fixup application before those
images can be considered loadable.

The unmap callback releases the reservation through
`xb_macho_unmap_dylib_image` and reports success only when ownership was
actually released.

## Windows fixture coverage

The new MSVC `/W4 /WX` integration probe prepares two independent synthetic
dylibs, passes both contexts to the generic dependency-ordered transaction,
and verifies both reach BOUND with valid mapped bytes. It then releases both
images through the adapter helper.

A second pass changes the second file after its plan was prepared by adding
unsupported chained-fixup metadata. The transaction must fail during
preflight, report the second image as invalid, and perform zero allocations
for both images. This demonstrates that all image validation still precedes
the first map callback.

## Explicit boundary

This is an end-to-end integration of the no-dependency/no-fixup fixture path,
not general dyld. The adapter does not resolve `LC_LOAD_DYLIB` dependencies,
perform symbol lookup, apply classic or chained fixups, register TLS/unwind
state, execute initializers, initialize Objective-C runtime state, or call
framework code. These synthetic images do not demonstrate that real Apple
framework binaries load or that Xcode can start on Windows.
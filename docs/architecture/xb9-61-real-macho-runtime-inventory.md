# XB9-61: Real Mach-O runtime file inventory

## Goal

Move beyond caller-authored synthetic image specifications by reading
caller-selected Mach-O files from disk and deriving their image identities,
dependency edges, and dependency-first order from load-command metadata.

## Inventory inputs

The caller supplies a bounded list of UTF-8 host paths and selects one
architecture (x86_64 or arm64) for the entire inventory. The existing file
reader selects the matching thin or FAT/FAT64 slice, reads the file under its
existing size limit, extracts dylib command metadata and ordered LC_RPATH
strings, and reports the selected slice offset and size.

Each supplied file must contain exactly one LC_ID_DYLIB. Its install name is
the graph identity. LC_LOAD_DYLIB, weak-load, re-export, lazy-load, and
upward-load records are retained as dependency names; LC_ID_DYLIB is not
treated as a dependency edge.

## Dependency graph

The new runtime file inventory adapter converts the extracted names into
edges between the explicitly supplied files using the existing exact-name
dependency inventory, then asks the existing graph planner for a
dependency-first order.

This deliberately fails closed when:
- a dependency does not match an image in the supplied set;
- two files declare the same install name;
- a file repeats the same dependency; or
- the dependency graph contains a cycle.

The inventory output is staged and committed only after every file, edge, and
order has been validated. A diagnostic identifies the failing stage and
reports the underlying file-reader, dependency-inventory, or graph status.

## Windows fixture coverage

The Windows MSVC /W4 /WX probe writes bounded Mach-O load-command fixture
files to disk and reads them back through the real file-reader API. It checks:
- a three-image dependency graph with the expected core, widget, app order;
- LC_ID_DYLIB and dependency extraction;
- ordered LC_RPATH retention;
- missing-dependency rejection;
- duplicate image-ID rejection;
- cycle rejection without changing the caller's prior inventory; and
- ARM64 slice selection through the architecture-aware file reader.

These are on-disk synthetic command-table fixtures, not genuine Apple
framework binaries. They validate the file-reader-to-inventory integration,
not actual framework loading.

## Explicit boundary

This stage inventories only the files explicitly supplied by the caller.
It does not yet walk a bundle or discover dependencies recursively, resolve
@rpath/@loader_path candidates to files, apply classic or chained fixups,
resolve symbols, connect these file records to the Windows MH_DYLIB mapping
adapter, run initializers, initialize Objective-C/Swift runtimes, or load
AppKit. The existing bounded mapper still accepts only its narrow x86_64
no-dependency/no-fixup subset.

It therefore does not establish general dyld compatibility or demonstrate
that Xcode starts on Windows.

# XB9-48: Plan decoded chained fixups before application

## Scope

Adds a read-only planning layer that connects the pointer words decoded by XB9-39 through XB9-44 to the chained import metadata and symbol lookup results from XB9-46 and XB9-47.

The plan is keyed by each decoded chain word's segment index, page index, page-relative offset, and file offset. It preserves the pointer format and raw word so later stages can audit the exact source record.

## Ordinal namespaces

The bind ordinal stored in a chained pointer is an index into the chained-import table. It is not the library ordinal stored inside that import-table record.

XB9-48 keeps these values separate:

- pointer import index: selects one record from the current LC_DYLD_CHAINED_FIXUPS import table;
- library ordinal: selects the importing image, main executable, or a dependency scope;
- export-trie re-export ordinal: selects a dependency from the image that owns the re-export record.

A bind plan entry records all three only where each applies; it never substitutes one ordinal namespace for another.

## Plan behavior

- Bind words are linked to their import-table records and the XB9-47 metadata-only symbol lookup result.
- Rebase words retain their decoded target and target-kind metadata, without calculating a destination address.
- Pointer addends and import-table addends remain separate fields; they are not summed or applied.
- Missing imports, ambiguous import indices, unavailable symbol lookup results, and duplicate chain file locations are reported explicitly.
- Unsupported pointer formats and supported formats whose chain words are not available remain visible in the segment summary rather than silently appearing as empty segments.

## Deliberate non-goals

The plan does not calculate slide-adjusted addresses, combine or apply addends, authenticate pointers, allocate or map images, change page protections, write process memory, perform runtime symbol interposition, call resolver functions, or execute code.

A status of symbol_metadata_available means only that an export record was found. It is not a resolved runtime address and does not mean a bind has been applied.

## Validation

Synthetic tests cover pointer-import-index versus dylib-library-ordinal separation, local and dependency export metadata, missing dependencies, separate addends, authenticated binds, rebase metadata, out-of-range import indices, duplicate chain locations, unsupported pointer formats, and absent decoded words. Existing parser and XB9-47 tests remain part of the repository Python test suite.

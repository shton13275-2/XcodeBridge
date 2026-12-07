# XB9-47: Resolve chained imports against supplied export metadata

## Scope

Adds a deterministic, metadata-only resolver for the chained import bindings produced by XB9-46. The caller supplies the importer, any dependency images to consider, and optionally the main executable as already parsed ThinImage objects.

The resolver does not open paths or discover dependencies. The dependency mapping is keyed by exact load-command dependency paths from the relevant image's ordered dylibs list. The same mapping is used for transitive dependencies encountered through export-trie re-exports.

## Lookup behavior

- Ordinal 0 searches the importing image's own export metadata.
- Positive ordinals are one-based indexes into the importing image's ordered dylib dependency list.
- Ordinal -1 searches the explicitly supplied main-executable image.
- Flat lookup (-2) and weak lookup (-3) remain marked as requiring runtime lookup.
- Other negative ordinals remain unsupported and unresolved.
- The selected image must have an exact CPU type and CPU subtype match with the importing image.
- Export names are matched exactly. Identical duplicate records from both supported export-trie sources are deduplicated; conflicting records with the same name are reported as ambiguous.

## Re-exports

When an export is marked as a re-export, its positive ordinal is interpreted against the re-exporting image's own ordered dylib list. The target image must be present in the caller-supplied dependency mapping. An empty re-export import name retains the symbol name being searched; a non-empty import name follows that renamed symbol. Cycles and re-export depth are bounded and reported explicitly.

This follows the observed dyld export lookup behavior: re-export records redirect lookup to a dependent dylib, with an empty imported name retaining the original name. See Apple's dyld source in dyld3/MachOLoaded.cpp.

## Result semantics

A successful result is resolved_export_metadata, not a live address. The parsed export record is returned as metadata, preserving kind, flags, address/offset, weak-definition state, and any stub/resolver fields. The resolver does not:

- convert export offsets to runtime addresses;
- apply chained-import or pointer addends;
- perform flat lookup, weak coalescing, or symbol interposition;
- invoke stub-and-resolver or static resolver functions;
- load dependencies, map images, write memory, or execute code.

A missing weak symbol is reported separately as weak_symbol_not_found; this stage does not synthesize or write a null pointer. A dependency image that was not supplied is not treated as a missing symbol, even for a weak import.

## Validation

Synthetic unit tests cover self and dependency exports, ordered ordinals, missing and incompatible dependencies, main-executable lookup, flat/weak lookup boundaries, weak versus strong missing symbols, renamed and empty-name re-exports, invalid re-export ordinals, missing re-export targets, cycles, depth limits, and ambiguous duplicate exports.

The Python suite is run by the repository's existing python-tests.yml workflow. The tests use synthetic metadata only; no Apple SDK, Xcode package, Apple framework binary, or third-party source is needed.

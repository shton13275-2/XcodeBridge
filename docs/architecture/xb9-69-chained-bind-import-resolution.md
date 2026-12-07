# XB9-69: Resolve chained binds through dependency ordinals

## Goal

Extend the XB9-68 same-image format-6 rebase stage with a bounded chained
import binder for already-mapped x86_64 MH_DYLIB images. Chained binds use the
importer's ordered dependency metadata to choose the exporting image. The
implementation does not perform process-wide symbol searches.

## Import decoding

The chain-intent collector retains each bind's:
- Segment index and segment-relative pointer offset.
- Import-table index and signed library ordinal.
- Absolute file offset and bounded length of the NUL-terminated symbol name.
- Signed import-record addend for formats 2 and 3 (format 1 uses zero).
- Signed 8-bit inline pointer addend.

The parser supports DYLD_CHAINED_IMPORT, DYLD_CHAINED_IMPORT_ADDEND, and
DYLD_CHAINED_IMPORT_ADDEND64. Weak imports and negative special ordinals are
rejected. Ordinal zero is retained as a self-image lookup; positive ordinals
must be within the declared dependency count.

## Runtime resolution

The runtime adapter first applies any supported same-image chained rebases.
It then resolves each chained bind:
- Ordinal zero selects the importing image.
- A positive ordinal selects exactly dependencies[ordinal - 1] in that
  importer's discovery snapshot. The dependency must be resolved and its
  discovery image must already have a mapped runtime image.
- The import symbol is resolved using the shared classic N_SECT / regular
  Export Trie resolver. Missing, ambiguous, unsupported, or unmapped exports
  fail the bind.
- The signed import addend is applied to the resolved host address with
  explicit overflow checking. The signed inline pointer addend is applied by
  the resolved-bind batch writer, also with overflow checking.

All pointer destinations, final values, and overlapping write sites are
validated before memory protection changes. The runtime adapter then makes
the mapped segments writable/non-executable, applies the full batch, restores
the original protections in reverse order, and flushes the instruction cache.
Only after chained rebases, chained binds, and the classic binding callback
succeed can the runtime transaction mark the image BOUND. Any failure causes
the dependency transaction to roll back the image.

## Windows verification

The parser probe covers all three import record formats, signed 32-bit and
64-bit addends, positive dependency ordinals, and self ordinal zero.

The runtime-adapter probe constructs two synthetic x86_64 MH_DYLIB files:
the dependency exports one external N_SECT symbol and the importer declares
that dependency. One DATA-page chain contains a same-image rebase followed
by a dependency bind. The rebase points to the importer's own TEXT segment;
the bind has import addend -1 and inline addend +2. The dependency-ordered
transaction must bind both images, verify both final Windows host pointers,
and release both mappings.

The shared resolved-bind API validates destinations and final addresses
without writing, then applies the batch only after the caller has prepared the
appropriate memory protections.

## Explicit boundary

Only the existing format-6 x86_64 subset is supported: 4 KiB pages, one
ordinary start per page, uncompressed symbols, same-image format-6 rebases,
and chained imports using the supported import formats. Weak imports,
negative special ordinals, flat/weak lookup, interposition, coalescing,
complete re-export semantics, resolver/stub terminals outside the existing
resolver, ARM64/ARM64E, root executable binding, initializers, authentic Apple
Frameworks, Objective-C/Swift startup, AppKit, and Xcode launch are not
implemented. All new runtime coverage uses synthetic Mach-O fixtures.

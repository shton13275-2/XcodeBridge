# XB9-65: Bounded Export Trie symbol resolution

## Goal

Extend XB9-64's exact-dependency symbol resolution so stripped or otherwise
symbol-table-light dylibs can expose bindable regular exports through a dyld
export trie. This stage adds symbol discovery only; it does not add rebasing or
chained-fixup application.

## Export trie inputs

The parser accepts either an export payload from LC_DYLD_INFO /
LC_DYLD_INFO_ONLY, or an LC_DYLD_EXPORTS_TRIE linkedit-data command. Duplicate
export-trie sources are rejected. The data range must be non-empty, within the
selected Mach-O slice, outside the load-command table, and no larger than 4 MiB.

The trie walker follows only the requested exact symbol path. It bounds ULEB
decoding, node offsets, edge names, and path depth; rejects unterminated edges,
multiple matching edges, out-of-range child nodes, repeated nodes/cycles, and
truncated terminal data; and does not recursively trust unrelated subtrees.

Only terminals with flags equal to zero are accepted. Their ULEB address is
treated as an image-relative offset from the preferred image base, translated
through the mapped image's minimum VM address, and required to land inside a
mapped segment. Re-exports, absolute exports, weak-definition terminals, and
stub/resolver terminals remain unsupported.

## Binding integration

XB9-64's LC_SYMTAB lookup remains preferred when it contains the requested
external N_SECT symbol. If no matching symbol-table entry exists, the binder
uses the export trie. The lookup still happens only against the exact image
selected by the import's positive dependency ordinal; it does not perform
global symbol search.

Before bind application, linkedit ranges are checked for overlap between
symbol records, string data, the classic bind stream, and the export trie.
All target resolutions are completed before the existing batch pointer writer
changes any mapped bytes.

## Windows fixture coverage

The parser probe verifies a valid regular export, a missing name, re-export and
absolute-terminal rejection, a cyclic node path, an out-of-range child offset,
and truncated child/terminal encodings.

The Windows MSVC /W4 /WX dependency-mapping integration fixture creates a
Widget import whose Core dependency has no LC_SYMTAB export entry but does
have an LC_DYLD_EXPORTS_TRIE entry. It verifies that the resulting Widget
pointer contains the actual mapped address of Core's export. The existing
LC_SYMTAB bind fixture and missing-export rollback fixture remain enabled.

## Explicit boundary

These are synthetic on-disk x86_64 Mach-O fixtures. The implementation does
not accept rebase payloads, weak/lazy binds, special dependency ordinals,
re-export terminals, absolute/weak/stub-resolver exports, chained fixups,
root-executable binding, TLS/unwind registration, initializers, Objective-C/
Swift initialization, Apple framework compatibility, AppKit, or Xcode startup.
Real Apple framework files have not been validated by this stage.

# XB9-64: Classic cross-dylib symbol binding

## Goal

Connect the existing classic bind-stream parser and transactional pointer writer
to the recursively discovered and dependency-mapped dylib set. The bind callback
runs only after the runtime transaction has mapped every image.

## Accepted command subset

The strict x86_64 MH_DYLIB mapper now accepts:
- LC_SYMTAB, with bounded 64-bit nlist and string-table extents;
- LC_DYLD_INFO or LC_DYLD_INFO_ONLY, with a bounded regular bind stream.

The dyld-info record is accepted only when rebase, weak-bind, lazy-bind, and
export-trie payload sizes are zero. The runtime binder rejects special dylib
ordinals and the bind-stream parser rejects weak symbol flags, threaded
opcodes, repeated-bind opcodes, non-pointer bind types, and unknown opcodes.

## Symbol lookup and ordinal handling

For each bind intent, the 1-based dylib ordinal indexes the load-command
dependency list captured by XB9-62. The corresponding discovered dependency
must be resolved and present in the mapped image set. The binder searches
that exact dependency's LC_SYMTAB for an externally visible N_SECT definition.
The symbol's preferred VM address must translate to an address inside one of
the dependency's mapped segments. There is no flat/global symbol lookup.

Only the regular classic bind stream is applied. A missing strong import,
missing symbol table, malformed symbol entry, unresolved dependency ordinal,
or unsupported stream causes the runtime bind callback to fail.

## Memory-write transaction

All intents are parsed and all target addresses are resolved before any pointer
is changed. The mapped image's segment descriptors are converted to bounded
allocation-relative ranges. Segment protections are temporarily changed to
writable and non-executable, the existing batch writer validates and stages
every destination/value, then original protections are restored and the
instruction cache is flushed.

A bind failure is returned through the existing runtime load transaction.
That transaction rolls back the mapped image set in reverse dependency order.
The mapping bridge retains ownership information if rollback cannot release
an allocation, as in earlier stages.

## Windows fixture coverage

The MSVC /W4 /WX dependency-mapping integration fixture now writes:
- a root executable that discovers Widget;
- Widget, which depends on Core and has one regular classic bind intent for
  _core_entry; and
- Core, which exports _core_entry through a synthetic LC_SYMTAB record.

The test verifies that the Widget data slot contains the actual mapped host
address of Core's exported symbol. A second fixture omits the export and
verifies that the runtime transaction fails at bind and rolls back its
mappings. Existing stale-dependency-metadata and chained-fixup rejection
fixtures remain in place.

## Explicit boundary

These fixtures are synthetic on-disk x86_64 Mach-O files. This is not a
complete dyld implementation. Weak/lazy binding, special ordinals, rebase
streams, export tries, chained fixups, root-executable binding, TLS/unwind
registration, initializers, Objective-C/Swift runtime initialization, Apple
framework compatibility, AppKit, and Xcode startup remain unsupported.

The export reader currently uses LC_SYMTAB N_SECT external definitions only.
Stripped binaries or binaries whose exports are available only through an
export trie will not resolve through this stage.

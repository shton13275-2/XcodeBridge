# XB9-72: Apply chained fixups to the root MH_EXECUTE

## Goal

Extend XB9-71's root classic-import binding path to support a bounded subset of
`LC_DYLD_CHAINED_FIXUPS` on the root x86_64 executable. Root rebases are
applied during mapping. Root chained imports are resolved only after the
already-discovered dependency dylibs have completed their map/bind transaction.

## Root image validation and rebase

The root loader recognizes one `LC_DYLD_CHAINED_FIXUPS` linkedit-data command.
Before allocating guest memory it:

- Requires the payload to fit within the source file and the unique
  `__LINKEDIT` segment's file-backed range.
- Rejects overlap with the classic rebase, bind, and export stream ranges.
- Reuses the shared chained-fixup parser to validate segment starts, page
  chains, imports, pointer format, symbol references, and dependency ordinals.
- Retains the validated payload offsets, pointer/bind/rebase counts, and
  `__TEXT` VM base in the loaded root image.

The supported root pointer format is x86_64
`DYLD_CHAINED_PTR_64_OFFSET` (format 6). Same-image rebase intents are
collected again from the immutable source slice, checked against segment
VM/file-backed ranges, and staged before the first write. The loader applies
the complete rebase batch while the allocation is still writable, then
installs the declared segment protections.

## Dependency-backed root imports

The application result now retains the root Mach-O file slice after mapping.
The source contains the symbol-name pool referenced by chained imports, so it
must remain alive until root chained binding finishes and application cleanup
releases it.

After the discovered dependency transaction reports every dylib as BOUND,
the root chained binder:

1. Re-decodes the validated chain payload and verifies its summary against
   the metadata retained by the root loader.
2. Resolves each supported positive library ordinal against the exact
   dependency entry in the root discovery snapshot.
3. Looks up the symbol in that already-mapped provider using the shared
   runtime N_SECT / regular Export Trie resolver.
4. Applies the signed import addend and pointer addend with overflow checks.
5. Validates the full set of root bind destinations before changing segment
   protections, applies the batch, and restores the original protections.

The original root file slice is released on successful application teardown
and on completed rollback. When cleanup is pending, ownership remains in the
application result so release can be retried safely.

## Windows fixture

The root application probe now includes one chained rebase and one chained
import bind in the root DATA segment. The rebase targets a location in the
root image. The bind selects the first declared dependency and resolves
`_root_symbol` from its mapped export. The positive test checks both final host pointer values,
including the pointer addend, before entering the controlled synthetic root
entry. A negative case changes only the chained import's symbol name while
leaving the classic root import resolvable; the chained phase must report
SYMBOL_UNRESOLVED and leave the caller's application result unchanged. The
positive test also verifies that the retained root source slice is freed by
application release.

The loader-core workflow additionally links `macho_chained_fixups.c` into
the standalone root-loader probe because the root loader now calls the shared
chained-fixup validator and collector.

## Explicit boundary

This is still a narrow fixture-backed loader, not a general-purpose dyld
implementation. Root chained self-ordinal imports, weak or special ordinals,
authenticated pointers, pointer formats other than format 6, compressed
symbol pools, multi-start pages, chained fixup interposition/coalescing,
initializers, terminators, TLV, Darwin process startup/stack ABI,
Objective-C/Swift initialization, Mach IPC, Apple system frameworks, AppKit,
and Xcode launch remain unsupported.

All runtime validation uses synthetic Mach-O fixtures. It does not establish
that an Apple-distributed Xcode binary runs on Windows.

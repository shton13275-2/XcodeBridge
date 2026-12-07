# XB9-71: Bind root MH_EXECUTE classic imports to mapped dylibs

## Goal

Extend XB9-70's root-plus-dylib mapping composition to resolve the root
executable's bounded regular classic pointer-bind stream against its already
mapped dependency dylibs. The dependency closure is still discovered before
mapping. The root is mapped first, then all non-root dylibs are mapped and
bound through the existing dependency transaction, and only then are root
imports applied.

## Root bind intent collection

The bounded MH_EXECUTE loader now:
- Retains the ordered count of dylib load commands and the LC_SEGMENT_64
  VM/file ranges and initial protections.
- Parses a single bounded LC_DYLD_INFO_ONLY regular bind stream using the
  shared classic bind-stream parser.
- Accepts positive dependency ordinals that fit the root's declared dylib
  load-command count and regular pointer bind types.
- Retains each bind's symbol, ordinal, segment index/offset, and signed addend.

The loader rejects weak/lazy bind streams, special or self ordinals, unsupported
bind opcodes/types, export-trie load commands, root chained fixups, and
initializers. Root rebases remain limited to the existing pointer-rebase subset.

## Dependency-backed resolution and application

After the non-root dependency transaction reports every dylib BOUND, the new
root binder maps ordinal n to exactly
discovery.images[0].dependencies[n - 1]. It requires that dependency to be
resolved and its image to be present in the dependency mapping result with a
BOUND transaction handle.

The root binder reuses the existing runtime N_SECT / regular Export Trie
resolver against the mapped provider's immutable source bytes. Provider file
slices are now owned by the dependency mapping result until its release API is
called. A missing, ambiguous, or unsupported symbol aborts the root bind phase.

Every root bind destination is checked to be within its declared segment's
file-backed and VM-backed bytes. The complete batch is validated for address
overflow, destination bounds, and overlapping writes before protections
change. The root segments are temporarily changed to writable/non-executable,
the entire batch is applied, and original protections are restored in reverse
order before the application result can be returned.

## Windows fixtures

The synthetic root executable now includes one regular bind intent in its
DATA segment. Its first dependency exports _root_symbol as an external N_SECT
symbol. The positive fixture verifies the root DATA pointer equals the
dependency's actual Windows host address, then calls the controlled
zero-argument LC_MAIN stub and expects 42.

A negative fixture removes the provider's symbol table entry. The application
must return ROOT_BIND_FAILED / SYMBOL_UNRESOLVED, publish no partial
application result, and release all root/provider mappings. Existing root
metadata revalidation and out-of-range LC_MAIN rejection tests remain.

## Explicit boundary

Only positive-ordinal regular classic pointer binds from the root to already
mapped dependency images are supported. Root self-ordinal lookup, flat/weak
lookup, weak/lazy binding, special ordinals, chained fixups, re-exports or
resolver terminals beyond the existing export resolver subset, interposition,
coalescing, root initializers, terminators, TLV, argv/envp setup, the Darwin
process stack ABI, Objective-C/Swift startup, Mach IPC, Apple system
frameworks, AppKit, and Xcode launch remain unsupported. The tests use
synthetic Mach-O files and do not establish authentic Xcode-on-Windows
compatibility.

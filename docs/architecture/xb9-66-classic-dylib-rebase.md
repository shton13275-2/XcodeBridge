# XB9-66: Classic pointer rebase integration for MH_DYLIB

## Goal

Extend the XB9-63/64/65 dependency-mapped MH_DYLIB transaction with a bounded
classic dyld pointer-rebase stage. It is deliberately separate from XB9-64's
classic import binder: rebase sites are parsed and validated before allocation,
then pointer targets are translated after mapping and before bind resolution.

## Supported rebase subset

The new bounded parser supports pointer-type classic rebase opcodes:
- REBASE_OPCODE_DONE;
- REBASE_OPCODE_SET_TYPE_IMM (pointer only);
- REBASE_OPCODE_SET_SEGMENT_AND_OFFSET_ULEB;
- REBASE_OPCODE_ADD_ADDR_ULEB;
- REBASE_OPCODE_ADD_ADDR_IMM_SCALED;
- REBASE_OPCODE_DO_REBASE_IMM_TIMES;
- REBASE_OPCODE_DO_REBASE_ULEB_TIMES;
- REBASE_OPCODE_DO_REBASE_ADD_ADDR_ULEB; and
- REBASE_OPCODE_DO_REBASE_ULEB_TIMES_SKIPPING_ULEB.

Each emitted pointer location must fit in both the selected segment's VM size
and file-backed size. Repeated/overlapping destinations, truncated/overflowing
ULEB values, out-of-range segment indices, unsupported types/opcodes, and
streams larger than 1 MiB fail closed. The parser stages the complete intent
list and returns no partial output on failure.

## Preflight and runtime application

The MH_DYLIB mapper accepts a bounded non-empty rebase payload in
LC_DYLD_INFO[_ONLY] and retains its offset/size in mapping-plan version 2.
Before any mapping is allocated, the mapper requires the payload to reside in
exactly one __LINKEDIT segment, parses every rebase site, reads its original
64-bit preferred VM pointer, and verifies that target is inside a mapped
segment. Rebase, bind, and export payload ranges must not overlap.

After all discovered dylibs have been mapped, the runtime bind callback
re-parses the validated rebase stream, stages every destination and its
translated Windows address, and only then temporarily changes mapped segments
to writable/non-executable protection. It writes all staged pointers, restores
the original segment protections, and flushes the instruction cache. The
existing runtime transaction treats any rebase failure as a bind-stage failure
and rolls back the mapped image set.

Classic rebases run before classic bind resolution. XB9-64 bind metadata checks
also reject overlapping rebase/bind/export and symbol-table payload ranges.

## Windows fixture coverage

The standalone MSVC /W4 /WX parser probe covers multiple supported opcodes,
malformed and truncated ULEB data, unsupported pointer type, segment bounds,
and duplicate fixup destinations.

The dependency-mapping fixture adds a Widget rebase site in __DATA whose
original pointer targets Widget's own __TEXT. After the transaction, the test
verifies the data slot equals the actual Windows mapped address. A companion
fixture gives that pointer an out-of-image target and verifies that the mapper
rejects it before the output mapping result or any allocation is changed.
The existing classic symbol bind and Export Trie bind tests remain in place.

## Explicit boundary

This stage is a narrow x86_64 MH_DYLIB classic pointer-rebase subset on
synthetic files. It does not support non-pointer rebase types, unsupported
classic rebase opcodes, weak/lazy binding, special ordinals, chained fixups,
rebase targets outside the same mapped image, root executable rebasing, TLS/
unwind registration, initializers, Objective-C/Swift runtime initialization,
authentic Apple frameworks, AppKit, or Xcode startup. No authentic Xcode or
Apple Framework binary has been tested by this stage.

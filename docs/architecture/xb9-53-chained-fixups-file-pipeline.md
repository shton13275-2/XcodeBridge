# XB9-53: File-based chained-fixup analysis pipeline

## Scope

XB9-53 connects the existing read-only Mach-O file parser to the chained
fixup-plan builder and aggregate static analyzer. The public entry point,
analyze_chained_fixup_file, reads one explicit path through parse_file and
analyzes every architecture slice in a thin or FAT Mach-O file.

## Pipeline

1. Enforce the configured file-size limit and parse the file from disk.
2. Iterate all architecture slices returned by the parser.
3. Build a chained-fixup plan for each parsed ThinImage.
4. Run site-coordinate mapping, bind-addend calculation, and rebase-target
   normalization through the aggregate analyzer.
5. Return per-slice details and totals for ready, invalid, unsupported, and
   unresolved entries.

The module also exposes a command-line entry point through
python -m xcodebridge.chained_file_analysis.

## Boundaries

- Only the explicitly supplied file is opened.
- Embedded dylib paths are not followed and dependency images are not opened.
- No Mach-O code is executed or mapped into a process.
- No runtime address or ASLR slide is calculated.
- No pointer authentication or fixup application occurs.
- No memory is modified.

## Validation

The tests write a synthetic ARM64 Mach-O file to disk. It contains one
LC_DYLD_CHAINED_FIXUPS command and one DYLD_CHAINED_PTR_64_OFFSET rebase
pointer. The same end-to-end entry point is tested against a file without
chained fixups, a size-limit violation, a non-Mach-O file, and a FAT Mach-O
container.

This verifies the file-to-report integration using valid Mach-O structures.
It does not validate an authentic Xcode.app executable or prove Windows
runtime compatibility. That requires a separately supplied real Xcode
binary and, later, actual loader/runtime validation.

# XB9-38: Decode chained-fixups page-start metadata

## Scope

Extends the read-only starts-in-segment inventory by interpreting page-start markers and their bounded overflow entries.

## Inventory

- DYLD_CHAINED_PTR_START_NONE pages are reported with no chain starts.
- Ordinary page-start entries are reported as one start offset.
- DYLD_CHAINED_PTR_START_MULTI entries resolve only within the declared page-start/overflow array.
- Overflow entries are collected until DYLD_CHAINED_PTR_START_LAST; each page receives a normalized list of encoded start offsets.
- Original page-start and overflow arrays remain available as raw metadata.

## Validation

Synthetic fixtures cover empty pages, ordinary starts, multiple starts through overflow entries, out-of-range overflow indices, and overflow lists missing the required LAST marker. All reads are limited to the already validated starts-in-segment structure.

## Safety and limitations

This stage decodes start-list metadata only. It does not read page contents, follow chained pointers, decode pointer encodings, calculate targets, apply fixups, allocate or modify memory, load images, or execute code. Tests use synthetic Mach-O fixtures; no authentic Xcode.app binary has been validated.

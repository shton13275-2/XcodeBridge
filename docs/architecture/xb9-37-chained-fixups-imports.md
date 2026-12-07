# XB9-37: Chained fixups imports and symbol pool

## Scope

Extends the read-only Mach-O parser to decode the import table and uncompressed symbol-name pool referenced by `LC_DYLD_CHAINED_FIXUPS`.

## Inventory

- Supports chained import formats 1, 2, and 3, including signed library ordinals, weak-import flags, name offsets, reserved bits, and signed addends.
- Resolves symbol names only for the uncompressed symbol format (format 0).
- Preserves unsupported symbol-pool formats as explicitly unsupported metadata; compressed symbol pools are not decompressed.
- Validates import-table extent, non-overlap with the symbol pool, and NUL-terminated symbol-name bounds.

## Validation

Synthetic fixtures cover all three import record layouts, negative ordinals and addends, weak imports, reserved bits, invalid name offsets, unsupported compressed symbol pools, and import/symbol range overlap. Existing starts-in-image parsing remains unchanged.

## Safety and limitations

This stage only reads and reports metadata. It does not resolve imports against libraries, follow chained pointer chains, apply fixups, map images, load libraries, modify files or memory, or execute code. Tests use synthetic Mach-O fixtures; no authentic Xcode.app binary has been validated.

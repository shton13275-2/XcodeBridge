# XB9-34: ARM64 fixup metadata inventory

## Scope

Adds read-only inventory of Mach-O relocation and dyld fixup metadata. It does not apply relocations, resolve symbols, map images, or execute code.

## Inventory

- LC_DYLD_INFO / LC_DYLD_INFO_ONLY: inventories rebase, bind, weak-bind, lazy-bind, and export stream ranges.
- LC_DYLD_CHAINED_FIXUPS: validates the header, version, imports format, relative offsets, and imports-table bounds.
- LC_DYLD_EXPORTS_TRIE: validates and inventories the linkedit payload range.
- 32-bit and 64-bit sections: exposes relocation table offsets/counts and validates each table range.

## Validation

Synthetic fixtures cover valid classic stream metadata, out-of-range streams, chained-fixups headers and import-table overflow, and section relocation range validation.

## Limitations

This is metadata inventory only. It does not decode rebase/bind opcodes, parse chained pointer formats or starts-in-image records, apply relocations, resolve symbols, implement dyld, or execute Mach-O code. Synthetic fixtures do not establish compatibility with an authentic Xcode installation.

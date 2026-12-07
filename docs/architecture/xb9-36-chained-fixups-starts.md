# XB9-36: Chained fixups starts metadata

## Scope

Parses the `dyld_chained_starts_in_image` segment-offset table and each present `dyld_chained_starts_in_segment` record inside an `LC_DYLD_CHAINED_FIXUPS` payload.

## Inventory

- Segment count and per-segment relative offsets.
- Segment structure size, page size, pointer format, segment offset, maximum valid pointer, and page count.
- The fixed page-start array and any trailing 16-bit overflow entries.
- Known pointer-format names; unknown formats are retained and explicitly marked unsupported.

## Validation

All reads are bounded by the chained-fixups payload. The parser validates the starts-in-image offset array, relative segment offsets, fixed segment header, declared structure size, and page-start array length before reading values. Synthetic tests cover valid metadata, out-of-range offsets, truncated page arrays, and unknown pointer formats.

## Safety and limitations

This stage inventories metadata only. It does not follow page-start chains, decode encoded pointer values, calculate fixup targets, modify memory or files, load images, or execute code. The tests use synthetic Mach-O fixtures; no authentic Xcode.app binary has been validated.

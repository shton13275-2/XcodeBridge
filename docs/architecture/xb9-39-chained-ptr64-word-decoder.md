# XB9-39: Decode 64-bit chained-pointer words

## Scope

Adds a pure decoder for one encoded 64-bit chained-pointer word in DYLD_CHAINED_PTR_64 (format 2) and DYLD_CHAINED_PTR_64_OFFSET (format 6).

## Decoded fields

- Bind words: 24-bit import ordinal, 8-bit addend, 19-bit reserved field, 12-bit next value
- Rebase words: 36-bit target, 8-bit high byte, 7-bit reserved field, 12-bit next value
- Rebase target meaning is labeled as a VM address for format 2 and a VM offset for format 6
- Reserved bits are preserved and reported with a zero-check flag

## Validation

Synthetic integer fixtures cover bind/rebase fields, both target interpretations, unsupported formats, and out-of-range input words.

## Safety and limitations

This is a one-word metadata decoder only. It does not read page contents, locate pointer words in a Mach-O file, follow the next field, resolve imports, calculate relocated addresses, apply fixups, allocate or modify memory, load images, or execute code. It does not yet decode ARM64E, 32-bit, kernel-cache, or other pointer formats. No authentic Xcode.app binary has been validated.

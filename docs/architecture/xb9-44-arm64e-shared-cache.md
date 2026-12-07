# XB9-44: Decode ARM64E shared-cache chained pointers

## Scope

Adds read-only decoding and page-bounded traversal for `DYLD_CHAINED_PTR_ARM64E_SHARED_CACHE` (format 13).

## Format-specific behavior

- Decodes the 34-bit shared-cache runtime offset for regular and authenticated rebases.
- Preserves the regular form's high8 and unused fields.
- Preserves authenticated diversity, address-diversity, and key-is-data metadata.
- Uses the 11-bit next field and 8-byte stride.
- Treats the format as rebase-only; no bind interpretation is applied.

## Validation

Synthetic fixtures cover regular and authenticated rebases, offset fields, invalid input ranges, and a two-word page-bounded chain.

## Safety and limitations

Read-only parsing. Pointer authentication is not performed, offsets are not converted into live addresses, and no fixups are applied. Formats 7, 10, and 14 remain unsupported by these ARM64E decoders. No authentic dyld shared cache or Xcode.app binary has been validated.

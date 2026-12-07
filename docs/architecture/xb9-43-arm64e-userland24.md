# XB9-43: Decode ARM64E USERLAND24 chained pointers

## Scope

Adds `DYLD_CHAINED_PTR_ARM64E_USERLAND24` (format 12) to the ARM64E read-only decoder and page-bounded chain walker.

## Format-specific behavior

- Supports the 24-bit bind ordinal and 8-bit zero field for unauthenticated bind words.
- Supports the 24-bit bind ordinal and 8-bit zero field for authenticated bind words.
- Preserves the signed 19-bit inline addend for unauthenticated binds.
- Uses VM-offset semantics for unauthenticated rebases.
- Uses the 8-byte `next` stride for chain traversal.

## Validation

Synthetic fixtures cover 24-bit unauthenticated/authenticated bind ordinals, zero fields, signed addends, VM-offset rebase semantics, and an 8-byte-stride two-word chain.

## Safety and limitations

Read-only parsing. Pointer authentication is not performed, imports are not resolved, targets are not relocated, and fixups are not applied. Formats 7, 10, 13, and 14 remain unsupported by this decoder. No authentic Xcode.app binary has been validated.

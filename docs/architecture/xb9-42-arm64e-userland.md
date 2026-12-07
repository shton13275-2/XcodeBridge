# XB9-42: Decode ARM64E userland chained pointers

## Scope

Adds read-only decoding and chain traversal for `DYLD_CHAINED_PTR_ARM64E` (format 1) and `DYLD_CHAINED_PTR_ARM64E_USERLAND` (format 9).

## Decoded fields

- Unauthenticated rebase and bind layouts, including signed 19-bit inline addends
- Authenticated rebase and bind layouts, preserving target, diversity, address-diversity, and key metadata
- Distinguishes VM-address targets (format 1) from VM-offset targets (format 9); authenticated rebase targets are reported as runtime offsets
- Uses the format's 8-byte `next` stride while walking page-bounded chains

## Validation

Synthetic fixtures cover both unauthenticated target interpretations, signed bind addends, authenticated rebase/bind metadata, unsupported format rejection, and an ARM64E userland two-word chain.

## Safety and limitations

Read-only static parsing only. Pointer authentication is not performed; authenticated metadata is reported as-is. Imports are not resolved, target addresses are not relocated, fixups are not applied, and no memory or files are modified. Formats 7, 10, 12, 13, and 14 remain unsupported by this decoder. No authentic Xcode.app binary has been validated.

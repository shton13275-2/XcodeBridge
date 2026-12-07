# XB9-50: Calculate chained bind addends without applying fixups

## Scope

XB9-50 introduces the first arithmetic stage after the XB9-48 plan and XB9-49 site-coordinate validation. It calculates the combined addend for each supported chained bind entry while keeping the result separate from any symbol address or pointer value.

## Format-specific rules

- `DYLD_CHAINED_PTR_64` (2) and `DYLD_CHAINED_PTR_64_OFFSET` (6) encode an unsigned 8-bit pointer addend.
- `DYLD_CHAINED_PTR_ARM64E` (1), `DYLD_CHAINED_PTR_ARM64E_USERLAND` (9), and `DYLD_CHAINED_PTR_ARM64E_USERLAND24` (12) encode a signed 19-bit pointer addend for unauthenticated binds.
- Authenticated ARM64E bind layouts do not contain an embedded pointer addend. Their effective pointer addend is therefore zero; the import-table addend remains independently present.
- The import-table addend is validated against the copy preserved in the fixup plan before summation.

The combined result is:

`combined_addend = effective_pointer_addend + import_table_addend`

The implementation uses checked signed 64-bit arithmetic and rejects malformed or inconsistent metadata.

## Plan metadata

XB9-48 now also retains the pointer's authenticated-bind flag and the authentication metadata fields needed by later stages. The calculator requires this distinction so an absent pointer-addend field is not guessed from a null value alone.

## Deliberate non-goals

This stage does not resolve a runtime symbol address, apply the combined addend to an address, compute rebased pointer values, derive or apply an ASLR slide, create PAC signatures, authenticate pointers, map images, change page protections, write memory, invoke resolver functions, or execute code. Rebase target calculations and shared-cache base resolution remain separate work.

## Validation

Synthetic tests cover unsigned 8-bit formats, signed 19-bit ARM64E formats, authenticated binds with no embedded addend, pointer-addend range checks, import-record/index consistency, unsupported shared-cache bind formats, and the non-bind skip path.

## Reference

The field layouts are cross-checked against Apple's open-source dyld `include/mach-o/fixup-chains.h`: https://github.com/apple-oss-distributions/dyld/blob/main/include/mach-o/fixup-chains.h

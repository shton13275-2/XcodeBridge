# XB9-51: Normalize chained rebase targets into explicit coordinate spaces

## Scope

XB9-51 reconstructs the static target offset represented by an already-decoded chained rebase word. It does not turn that offset into a process address or modify the pointer slot.

## Preferred load address

The preferred load address is obtained from the image's unique `__TEXT` segment, matching dyld's `UnsafeHeader::preferredLoadAddress()` definition. It is not inferred from the lowest segment address.

## Format-specific normalization

| Pointer format | Unauthenticated target field | Authenticated target field |
|---|---|---|
| 1 `ARM64E` | VM address; subtract preferred `__TEXT` address | Image-relative runtime offset |
| 2 `64` | VM address; subtract preferred `__TEXT` address | Not supported by format |
| 6 `64_OFFSET` | Image-relative VM offset | Not supported by format |
| 9 `ARM64E_USERLAND` | Image-relative VM offset | Image-relative runtime offset |
| 12 `ARM64E_USERLAND24` | Image-relative VM offset | Image-relative runtime offset |
| 13 `ARM64E_SHARED_CACHE` | Shared-cache-relative offset | Shared-cache-relative runtime offset |

For the VM-address forms, dyld subtracts the preferred load address from the low target field, then preserves `high8` separately as the pointer's top-byte metadata. Offset forms are not adjusted by the preferred load address. Authenticated ARM64E rebase fields are runtime offsets and retain their authentication diversity/address-diversity/key metadata without performing PAC operations.

Format 13 remains in the shared-cache coordinate space. No shared-cache base is guessed, and it is never mislabeled as an image-relative offset. Format 14 segmented rebases remain unsupported because the existing XcodeBridge parser does not decode that pointer format or supply its segment-offset table.

## Output contract

Image-relative results expose an untagged `image_relative_vm_offset`, optional `high8`, and a separate `image_relative_vm_offset_with_high8` metadata value. Shared-cache results use their own `shared_cache_offset` fields. Every result explicitly states that no runtime address, ASLR slide, or pointer authentication was performed.

## Validation

Synthetic tests cover formats 1, 2, 6, 9, 12, and 13; authenticated and unauthenticated ARM64E targets; top-byte preservation; missing/ambiguous `__TEXT`; preferred-address underflow; target-kind mismatches; field widths; reserved fields; authentication metadata; unsupported format 14; and the non-rebase skip path.

## Apple dyld source references

- `include/mach-o/fixup-chains.h`: pointer-format field layouts and target-kind comments.
- `mach_o/ChainedFixups.cpp`: `PointerFormat_Generic_arm64e::parseChainEntry`, `PointerFormat_DYLD_CHAINED_PTR_64::parseChainEntry`, and `PointerFormat_DYLD_CHAINED_PTR_ARM64E_SHARED_CACHE::parseChainEntry`.
- `mach_o/UnsafeHeader.cpp`: `UnsafeHeader::preferredLoadAddress()`.
- `common/MachOLoaded.cpp`: the later runtime fixup path, intentionally not implemented by this stage.

Source: https://github.com/apple-oss-distributions/dyld

# XB9-123: Inventory Objective-C selector references

## Goal

Enumerate the `__objc_selrefs` pointer slots in each supported x86_64 Mach-O
image, prove what selector string each slot points to, and add those mapped
string addresses to the XB9-122 canonical selector-ID space.

## Implemented

- `objc_selrefs_reader` scans bounded Mach-O load commands and sections and
  enumerates every pointer-sized entry in every `__objc_selrefs` section.
- Direct preferred-VM pointers and the supported x86_64
  `DYLD_CHAINED_PTR_64_OFFSET` (format 6) REBASE intents are decoded. A BIND at
  a selector-reference slot is rejected as unsupported: this stage does not
  guess an external selector address or resolve it by name.
- Every selector target must point to a nonempty, NUL-terminated string in a
  file-backed segment of the same image. Capacity limits, section geometry,
  fixup metadata, slot ranges, and duplicate slots are checked.
- `objc_selrefs_plan` matches image identities against the dependency-discovery
  snapshot, maps each slot and target string through readable mapped segments,
  and checks that the pointer currently stored in mapped memory equals the
  mapped target string address. The copied selector bytes must also match the
  parser inventory.
- `objc_selector_pool_build_with_selrefs` starts with method-list selectors,
  then adds each selref target as an address alias or interns a new selector
  name. The pointer slot is retained as candidate metadata; the selector value
  itself is the mapped string address.
- Reader, mapping plan, and pool extension stage their outputs and commit only
  after validation succeeds.

## Validation

The Windows x64 workflow compiles with MSVC `/W4 /WX /std:c11`. Synthetic
fixtures cover direct pointers, chained format-6 rebases, malformed targets,
capacity exhaustion, unchanged outputs on failure, image identity checks,
mapped slot/target validation, and merging selref-only names or alternate
addresses into existing selector IDs.

## Boundaries

This is still a bounded x86_64 subset, not a complete dyld implementation.
Chained BIND entries inside `__objc_selrefs`, multi-start chained pages,
other pointer formats, non-file-backed selector strings, and unsupported
legacy fixup encodings remain fail-closed. The mapped plan verifies existing
loader output; it does not patch selector slots, run runtime registration,
invoke IMPs, or connect the ID pool to the XB9-117 dispatch thunk. No actual
Apple-built Xcode binary has been validated by these synthetic probes.

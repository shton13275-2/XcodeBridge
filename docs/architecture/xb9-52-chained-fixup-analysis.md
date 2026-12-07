# XB9-52: Aggregate static chained-fixup analysis

## Scope

XB9-52 combines the existing site-coordinate validator, bind-addend calculator,
and rebase-target normalizer into one report indexed by the original fixup-plan
entry. It is an orchestration layer: it does not apply fixups or create live
process pointers.

## Per-entry behavior

- Every entry retains its original plan status and location mapping result.
- Bind entries include the static combined addend result. Symbol/export metadata
  availability is classified separately, because valid addend arithmetic does
  not imply that a symbol has been resolved.
- Rebase entries include their normalized image-relative or shared-cache-relative
  target result.
- Location failures take precedence: a mathematically valid target is not
  considered ready if the pointer site cannot be mapped consistently.
- Unsupported pointer formats/kinds, malformed entries, unresolved symbols,
  and invalid site coordinates remain distinct report statuses.

## Output boundary

The report explicitly states that no runtime address was computed, no ASLR slide
was applied, no pointer authentication was performed, no fixup was applied, and
no memory was modified. It is static compatibility evidence only.

## Validation

Synthetic orchestration tests cover bind/rebase result correlation, unresolved
symbol metadata, location-failure precedence, unsupported formats, malformed
entries, and input validation. The underlying stages retain their own focused
tests in test_fixup_locations.py, test_fixup_values.py, and
test_fixup_targets.py.

This stage does not establish compatibility with an authentic Xcode.app binary.

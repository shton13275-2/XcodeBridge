# XB9-68: Apply same-image x86_64 chained rebases

## Goal

Extend XB9-67 preflight into a bounded runtime application step for the
format-6 chained pointer rebase subset. Chained bind imports remain unsupported
and cause the image's bind callback to fail before any chained pointer write.

## Application contract

The runtime adapter decodes the validated chain into caller-owned intents,
then stages every destination host pointer and every resolved same-image
target host pointer before changing memory protection. It requires every
chain word to be a rebase and verifies that the decoded counts match the
immutable mapping plan.

Only after the complete batch has been staged does the applier temporarily
make each mapped segment writable and non-executable. It applies the pointer
writes, restores segment protections in reverse order, and flushes the mapped
image's instruction cache. The image is considered bound only after this
operation and the existing classic-binding callback both succeed.

The runtime image tracks whether chained rebases have already been applied so
the adapter does not apply the same chain twice during one prepared-image
lifetime. The input file bytes must remain immutable for that lifetime, as
already required by the runtime adapter contract.

## Supported subset and limits

- Only the XB9-67 preflight subset is accepted: x86_64 format 6, 4 KiB pages,
  one ordinary chain start per page, uncompressed symbols, and same-image
  targets with the native subset's zero-high8 restriction.
- All pointer sites must remain in file-backed and VM-backed bytes of their
  declared segment. All resolved targets must map into a segment of the same
  image.
- A chain containing one or more bind sites is rejected by this stage before
  any rebase is written. Import ordinals and symbol names are already
  preflighted but are not yet resolved to live addresses.
- Classic rebase/bind streams cannot be combined with the chained payload in
  this mapper subset; ambiguous mixed processing order remains rejected.
- Any allocation, collection, target translation, destination translation,
  or protection-acquisition failure occurs before the first pointer write.
  A protection-restoration or instruction-cache failure reports failure so the
  outer dependency transaction can roll back the mapped image.

## Windows verification

The runtime-adapter probe builds a synthetic three-segment x86_64 dylib with
one chained rebase from __DATA into __TEXT. It runs the full map/bind
transaction, checks that the pointer contains the actual Windows host address
of the target, checks that BOUND is reached only after application, verifies
the original segment protections were restored, and releases the image.

The parser probe also verifies that chain collection produces the expected
segment index, segment offset, target offset, bind import index, and inline
addend. The Windows loader-core workflow compiles the applier with MSVC
/W4 /WX and includes it in the runtime-adapter and dependency-mapping probes.

## Explicit boundary

This stage does not apply chained bind sites, resolve chained imports, handle
ASLR slide semantics beyond this preferred-base same-image subset, support
high8 rebases, support ARM64/ARM64E or other pointer formats, interpret
multi-start pages, load root executables, execute initializers, or establish
authentic Apple Frameworks, Objective-C/Swift, AppKit, or Xcode compatibility.
Fixtures remain synthetic Mach-O files.

# XB9-56: Dependency-ordered Mach-O runtime transaction

## Goal

Connect the existing dependency graph planner and image lifecycle ledger to a
single bounded runtime orchestration API. Earlier increments provided these
parts independently: dependency-first ordering (XB9-22), lifecycle state
tracking (XB9-23), a bounded Windows mapping core (XB9-17), and transactional
classic bind application (XB9-21). XB9-56 supplies the missing coordinator
contract around validation, mapping, binding, and rollback.

## Transaction phases

The caller supplies a fixed list of image specifications, dependency edges,
and four synchronous callbacks:

1. **Validate all images.** Every validation callback must succeed before the
   first mapping callback is allowed to run.
2. **Map in dependency order.** The existing graph planner computes an order
   in which dependencies precede dependents. Each successful map returns an
   opaque caller-owned mapping handle.
3. **Bind in dependency order.** Binding starts only after all images have
   mapped successfully. The lifecycle ledger enforces that direct dependencies
   have already reached the mapped and bound states.
4. **Commit at BOUND.** The transaction returns with mappings owned by the
   caller. No image initializer or entry point is invoked.
5. **Rollback on map/bind failure.** Successfully mapped images are passed to
   the unmap callback in reverse mapping order. Rollback continues after an
   individual unmap failure. Any handle that could not be released remains
   reported in the result for caller recovery.

The image count is capped at 32 and the dependency edge count at 256, matching
the existing graph and lifecycle limits. Duplicate names, invalid edges,
cycles, missing callbacks, and oversized inputs are rejected before any
operation callback runs.

## Callback ownership contract

A nonzero callback result means success. Validation is read-only. A failed map
callback must clean up its own partial allocation before returning zero;
ownership transfers to the coordinator only on success. A failed bind causes
the entire successful mapping set to be rolled back. An unmap callback returns
nonzero only after it has released the mapping. The caller must serialize
access and must not mutate image specifications or graph inputs while the
transaction is running.

If rollback partially fails, the result distinguishes the original failure
from rollback failure, records the first image whose unmap failed, and retains
the corresponding opaque handle. The caller can then report or recover the
remaining mapping rather than having it silently forgotten.

## Windows validation

The MSVC /W4 /WX probe checks:
- successful four-image dependency-first validation, mapping, and binding;
- validation failure before any mapping;
- map failure with reverse-order rollback;
- bind failure with rollback of the complete mapped set;
- rollback failure while preserving the unreleased handle and continuing other
  unmap attempts;
- cycle and duplicate-name rejection before callbacks; and
- required callback validation.

The Windows loader-core workflow compiles this coordinator together with the
existing graph planner and lifecycle ledger and runs the probe.

## Explicit boundary

This coordinator does not itself parse Mach-O files, find dylibs, map a
segment, resolve a symbol, apply fixups, change page protections, run
initializers, invoke Objective-C runtime hooks, or execute an entry point.
Those concrete operations must be supplied by platform adapters and validated
as separate stages. The callback interface and test harness do not establish
general dyld compatibility or prove that an authentic Xcode.app can run on
Windows.

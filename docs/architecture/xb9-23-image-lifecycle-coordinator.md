# XB9-23: Bounded image lifecycle coordinator

## Scope

This increment adds a caller-owned lifecycle ledger for a bounded inventory of Mach-O images. It records five explicit states: discovered, validated, mapped, bound, and initialized.

The ledger is deliberately separate from the operations it records. The caller must complete the corresponding validation, mapping, binding, or initialization work before advancing a record. The ledger does not perform those operations.

## Dependency rules

- Dependency edges use the XB9-22 direction: a dependent image points to the image it requires.
- Duplicate dependencies, invalid indices, self-dependencies, and multi-image cycles are rejected.
- Mapping, binding, and initialization are blocked until every direct dependency has reached the same or a later lifecycle state.
- State changes advance exactly one step; skipped, repeated, and backwards transitions are rejected.
- The registry is fixed-capacity: 32 images, 256 edges, and 256-byte install-name fields.

## Failure behavior

An unsuccessful transition leaves the image state unchanged. Names are copied into registry-owned fixed buffers. The registry performs no heap allocation and has no filesystem or platform loader dependency.

## Windows fixture coverage

The MSVC `/W4 /WX` probe verifies dependency-first progression, blocked mapping while a dependency is not ready, invalid/skipped transitions, duplicate image and dependency rejection, invalid indices, unterminated names, and cycle rejection.

## Explicit limitations

This is bookkeeping and ordering enforcement, not a dyld implementation. It does not parse Mach-O files, resolve Darwin path tokens, map executable pages, apply relocations or binds, expose exports, call initializers, implement rollback/unload, or provide thread synchronization. In particular, it assumes the caller has selected an acyclic dependency model; real-world dyld behaviors involving cyclic image references and re-entrant initialization require separate design and fixtures.

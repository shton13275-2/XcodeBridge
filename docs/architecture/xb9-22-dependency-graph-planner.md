# XB9-22: Bounded multi-image dependency graph planner

## Scope

This increment introduces a deterministic graph planner for an inventory of already-discovered Mach-O images. It computes dependency-first initialization order from caller-supplied image identities and edges.

An edge `A -> B` means image A depends on image B. Therefore B must appear before A in the resulting order.

## Implemented behavior

- Supports at most 32 image records and 256 dependency edges.
- Requires non-empty, NUL-terminated install names within the fixed 256-byte field.
- Rejects duplicate image install names and duplicate edges.
- Rejects out-of-range edge indices and self-dependencies.
- Detects multi-node dependency cycles.
- Uses deterministic input-index tie breaking when multiple images are ready.
- Stages the complete order locally and only copies it to caller storage after successful validation.
- Sets the output count to zero on failure and leaves the order buffer unchanged.

## Deliberate boundary

The caller is responsible for parsing Mach-O metadata and mapping each install name to an image record. This planner does not search `@rpath`, `@loader_path`, or `@executable_path`; open files; load dylibs; resolve exports; allocate or map guest memory; apply binds; or run initializers. It is a graph algorithm, not a dyld implementation.

No host DLL search behavior is used as a substitute for Darwin dependency semantics. Future path-resolution work must have its own bounded, fixture-driven specification.

## Windows validation

The MSVC `/W4 /WX` workflow compiles and executes fixtures covering:

- a diamond dependency graph and dependency-first order;
- deterministic ordering of independent ready nodes;
- multi-node and self cycles;
- duplicate edges;
- out-of-range edge indices;
- duplicate install names;
- unterminated install names;
- failure atomicity for the output order buffer.

## Next integration boundary

A later increment may connect parsed `LC_LOAD_DYLIB` metadata to a caller-owned image inventory, but only after defining explicit path-token semantics, image identity rules, and missing/ambiguous dependency behavior. This increment does not claim that any Mach-O image is actually loaded.

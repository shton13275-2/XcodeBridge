# XB9-24: Mach-O dependency inventory adapter

## Goal

Connect the existing metadata-only dylib parser output to the bounded dependency graph planner. This increment converts exact install-name references into image-index edges so the graph planner can calculate dependency-first order.

## API and behavior

`runtime/windows/macho_dependency_inventory.h` accepts a caller-owned inventory. Each image supplies its own identity and a list containing only its parsed `LC_LOAD_DYLIB` install names. The `LC_ID_DYLIB` identity is supplied separately as the image's `install_name`.

The adapter:

- validates image and dependency names, counts, pointers, and capacities;
- rejects duplicate image identities and duplicate dependencies;
- resolves each dependency by exact string equality against the supplied inventory;
- rejects missing and self dependencies;
- stages all edges in fixed local storage and copies them to caller storage only after every check succeeds;
- performs no heap allocation, filesystem access, path-token expansion, image mapping, symbol resolution, or code execution.

The output edge direction matches XB9-22: a dependent image points to the image it requires. The resulting edges can be passed directly to `xb_dyld_plan_initialization_order`.

## Tests

The MSVC probe verifies a four-image graph with a shared dependency, exact dependency-first order, missing dependency, self dependency, duplicate dependency, duplicate image identity, and transactional output behavior when capacity is insufficient.

## Scope boundary

This is inventory-to-graph integration, not dyld. Exact-name matching does not implement `@rpath`, `@loader_path`, `@executable_path`, version compatibility selection, filesystem search, re-entrant loading, cyclic initialization, mapping, binding, or initializers. A caller must supply the complete image inventory and perform actual operations separately.

## Validation

The Windows workflow compiles the adapter and probe with MSVC `/W4 /WX`, then executes the fixtures. This proves only the bounded synthetic inventory contract.

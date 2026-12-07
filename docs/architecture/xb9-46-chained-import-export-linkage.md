# XB9-46: Chained import and export metadata linkage

## Scope

Adds static linkage hints between chained-fixups import records, the image's load-command dependency order, and locally parsed export-trie symbols.

## Linkage metadata

- Library ordinal 0 is classified as a self-image lookup and matched against this image's export names.
- Positive ordinals map to the corresponding ordered dylib dependency path.
- Special ordinals -1, -2, and -3 are labeled main-executable, flat-lookup, and weak-lookup scopes.
- Out-of-range and unsupported ordinals remain explicitly unresolved.
- Weak-import flags and import addends are preserved.

## Validation

Synthetic tests cover self-export matches and misses, dependency path mapping, special lookup scopes, invalid ordinals, and unavailable compressed symbol names.

## Safety and limitations

This is metadata association only. It does not load dependencies, perform flat/weak lookup across a process, resolve external exports, apply addends, relocate addresses, or execute code. External dependency imports are intentionally marked as not loaded.

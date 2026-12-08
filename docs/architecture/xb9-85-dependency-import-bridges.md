# XB9-85: Apply symbol bridges to dependency dylib imports

## Goal

XB9-84 made the root application's generated import thunks owned by the
application result and applied their registry during root classic and chained
binds. Dependency dylibs already had their own dependency-ordered transaction,
but their bind callbacks still wrote direct export addresses. XB9-85 passes
the same exact-symbol registry through that transaction.

## API and propagation

A new API,
`xb_macho_map_discovered_dylib_images_with_import_bridges`, accepts an
optional `xb_macho_import_bridge_registry`. The original
`xb_macho_map_discovered_dylib_images` remains source-compatible and
delegates with a NULL registry.

The dependency mapping context now carries the registry to both classic and
chained bind callbacks. The root application mapper uses the new API with the
same registry it later supplies to root binding. Thus an application-owned
thunk can be selected consistently when an imported symbol is referenced by
the root executable or by any mapped dependency dylib.

## Binding semantics

- Classic binds first resolve the imported symbol from the exact dependency
  selected by its ordinal, then apply the exact-symbol bridge override before
  writing the pointer.
- Chained binds first resolve the symbol from the ordinal-selected image, then
  apply the exact-symbol override, then add the decoded import addend and the
  inline pointer addend in the normal chained-bind batch.
- A NULL registry preserves the previous direct-export behavior.
- The registry contains caller-supplied prototype/ABI metadata because Mach-O
  bind records do not encode C function signatures.

## Validation

The Windows dependency mapping probe creates a root -> Widget -> Core
dependency graph and exercises two independent Widget fixtures. The bounded
mapper intentionally rejects a dylib that combines a classic bind stream and
chained-fixups metadata, so the probe keeps those supported forms separate:

- The classic fixture contains a regular pointer bind for `_core_entry`.
  With the exact-symbol bridge registry enabled, the Widget import slot must
  contain the selected bridge address.
- The chained fixture contains a format-6
  `DYLD_CHAINED_PTR_64_OFFSET` chain for `_core_entry`, with a preceding
  valid rebase entry and an inline pointer addend of +3. The Widget import
  slot must contain the selected bridge address +3.

Each fixture uses its own dependency mapping transaction and releases its
mapped images before the other fixture is written. The normal mapping fixture
continues to verify direct binding with a NULL registry, so the legacy API
path remains covered.

## Boundaries

The registry is exact-name and caller-defined. It does not infer prototypes,
automatically create thunks for every import, or translate arbitrary ABIs.
XB9-85 applies the registry to the supported classic and chained import
subsets in the existing dependency transaction. Unsupported weak/special
ordinals, other chained pointer formats, unsupported export forms, and
initializer commands remain unsupported. Tests use synthetic Mach-O files;
no genuine Xcode binary or Apple framework is loaded or executed.

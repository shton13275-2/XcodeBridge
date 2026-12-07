# XB9-26: Mach-O LC_RPATH extraction and dylib path planning

## Goal

Connect the bounded Mach-O load-command metadata parser to the lexical dylib
path candidate planner, so `@rpath/<suffix>` candidates can be generated from
the requesting image's own `LC_RPATH` commands rather than requiring the
caller to pre-extract those strings.

## Implementation

- Add `xb_macho_inspect_rpaths` to the metadata parser.
- Recognize `LC_RPATH` (`0x8000001C`) in 64-bit x86_64 Mach-O load commands.
- Validate command extents, the path offset, a non-empty NUL-terminated path,
  and fixed-size output limits.
- Preserve the exact command order and lexical path spelling.
- Stage all extracted paths before copying to caller storage; failures leave
  the output array unchanged and set the reported count to zero.
- Add `xb_macho_resolve_dylib_path_candidates_from_image`, which extracts
  `LC_RPATH` from the supplied loader image and passes the ordered values to
  the existing path candidate planner.
- Extend the Windows MSVC probes to cover valid ordered runpaths, malformed
  offsets, capacity failures, and image-backed `@rpath` candidate generation.

## Scope and limitations

This remains a metadata and candidate-planning layer. It does not open or
search the filesystem, select the first existing candidate, normalize
`.`/`..` path segments, implement dyld fallback locations, recursively load
dependencies, map images, bind symbols, or execute initializers.

Only bounded 64-bit little-endian x86_64 Mach-O load-command tables are
accepted by this parser. Runpath strings are copied as supplied by the image;
their tokens are expanded later by the path planner using the loader and
executable paths provided by the caller.

## Validation

The Windows loader-core workflow compiles the metadata parser and resolver
together under MSVC with `/W4 /WX /std:c11`, then runs:
- metadata extraction fixtures for two ordered `LC_RPATH` commands;
- malformed path-offset and insufficient-capacity checks;
- the image-backed `@rpath` candidate planning probe;
- the existing loader, bind, dependency, lifecycle, and path-planning probes.

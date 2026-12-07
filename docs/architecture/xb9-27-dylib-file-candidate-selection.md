# XB9-27: Ordered dylib file candidate selection

## Goal

Add the bounded selection stage after XB9-25/XB9-26 candidate planning. Given
an ordered list of Mach-O dylib path candidates, select the first candidate
that the host filesystem adapter confirms is a usable file.

## Implementation

- Add xb_macho_select_existing_dylib_candidate.
- Probe candidates sequentially in their existing order; stop at the first
  FOUND result.
- Treat NOT_FOUND as a normal search miss and continue.
- Stop on PROBE_ERROR rather than silently skipping a filesystem error.
- Validate candidate path termination and enforce the planner's fixed maximum.
- Preserve output transactionality: on failure the selected-candidate output
  is unchanged and the selected index is SIZE_MAX.
- Add an MSVC /W4 /WX /std:c11 probe covering ordered selection, all-missing,
  probe failure, empty input, and malformed candidate data.

## Host filesystem boundary

The resolver accepts a callback rather than embedding a filesystem API. The
host adapter must translate Mach-O paths into the mounted macOS filesystem
namespace when necessary and return FOUND only for a usable regular file.
This keeps path policy separate from host-specific path mapping and file
inspection. A Windows probe is included for UTF-8 paths already translated into
the host namespace; it uses MultiByteToWideChar and GetFileAttributesW and
rejects directories. The production macOS-volume mapper and file-opening
implementation are not part of this step.

## Limitations

This step selects a path only. It does not open/read the selected file, parse
its Mach-O header, recursively discover its dependencies, resolve @rpath
relative to nested images, or map/bind/initialize the image.

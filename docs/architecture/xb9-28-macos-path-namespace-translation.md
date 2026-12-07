# XB9-28: Bounded macOS path namespace translation

## Goal

Translate absolute POSIX paths recorded in Mach-O load commands into the
Windows host path namespace used to access a mounted macOS filesystem.

## Implementation

- Caller supplies up to eight explicit source-to-host prefix mappings.
- Longest matching source prefix wins, with component-boundary matching
  (so /System does not match /Systematic).
- POSIX suffix separators are converted to Windows backslashes.
- Destination roots must be drive-rooted or UNC paths.
- Dot and dot-dot components are rejected to avoid lexical traversal.
- Translation is staged and output remains unchanged on failure.
- MSVC /W4 /WX /std:c11 fixtures cover longest-prefix selection, prefix
  boundary behavior, multiple roots, traversal rejection, output capacity,
  and invalid arguments.

## Boundary

This is lexical path translation only. It does not access the filesystem,
resolve symlinks or reparse points, establish that the host path is the
intended macOS volume, or open/map a Mach-O image. The mapping table must be
configured by the host integration layer. Filesystem probing can then use
the translated path through XB9-27's Windows file probe.

## Next

The next integration step is to pass translated paths into the file resolver,
open the selected image with bounded file I/O, validate its Mach-O header,
and then feed parsed dependency names into the existing inventory and graph
planners. Recursive loading remains deliberately outside this step.

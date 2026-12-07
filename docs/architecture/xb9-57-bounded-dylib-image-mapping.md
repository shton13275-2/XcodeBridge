# XB9-57: Bounded x86_64 MH_DYLIB image mapping

## Goal

Add the first concrete Windows mapping path for an explicitly supplied Mach-O
dynamic library. The mapper is separate from the existing XB9-17 MH_EXECUTE
loader so the executable parser does not silently broaden its accepted input
format.

## Supported image subset

The mapper accepts a little-endian 64-bit x86_64 MH_DYLIB with:
- one LC_ID_DYLIB command carrying a bounded install name;
- one or more LC_SEGMENT_64 commands (at most 16);
- segment commands without section tables;
- page-aligned, non-overlapping VM ranges and file-backed ranges;
- file-backed segment data fully contained in the supplied file;
- segment protections within the Mach-O protection bit set, with no
  writable-and-executable segment; and
- one executable, readable __TEXT segment.

The total reserved VM span and input file are each limited to 64 MiB. The
mapper reserves and commits one Windows allocation, copies file-backed
segment contents, relies on zero-initialized allocation for segment tails and
VM gaps, marks the full range no-access, and then applies each segment's
requested initial protection. Address translation succeeds only for an
address inside a mapped segment; addresses in VM gaps are rejected.

## Deliberately rejected metadata

For this first mapping step, the load-command allowlist is intentionally
strict: only LC_SEGMENT_64 and LC_ID_DYLIB are accepted. Dependency
commands, LC_DYLD_INFO, LC_DYLD_CHAINED_FIXUPS, exports, symbol tables,
initializers, and every other unimplemented command are rejected before
allocation. This avoids presenting an image with unapplied imports or fixups
as load-ready.

## Windows fixture coverage

The MSVC /W4 /WX probe maps a synthetic three-segment dylib containing
__TEXT, __DATA, and __LINKEDIT. It checks install-name extraction,
segment byte copying, zero-filled segment tails, no-access VM gaps, final
page protections, segment-only address translation, and clean unmapping.

Negative fixtures verify rejection before allocation for wrong file type,
wrong architecture, chained-fixup metadata, duplicate or missing install
name, overlapping VM ranges, writable-and-executable text, and an
out-of-file segment range. Null and empty API arguments are also checked.

## Explicit boundary

This is a concrete image-mapping primitive, not a general dylib loader. It
does not resolve dependency paths, map dependencies, apply classic or chained
rebases, bind imports, expose or resolve exports, register unwind/TLS data,
run initializers, call Objective-C runtime hooks, or execute the mapped image.
A synthetic fixture passing this probe does not establish that real Xcode
frameworks can be loaded or that Xcode can start on Windows.

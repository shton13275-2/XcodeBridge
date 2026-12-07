# XB9-58: Read-only dylib validation plans and tracked unmapping

## Goal

Separate parsing and validation from Windows guest-memory allocation so a
runtime transaction can validate every candidate image before mapping any
image. Also make the ownership result of unmapping explicit.

## Validation plan

`xb_macho_validate_dylib_image` parses the bounded x86_64 MH_DYLIB subset
and fills a value-type `xb_macho_dylib_image_plan`. It performs no
`VirtualAlloc`, `VirtualProtect`, or instruction-cache operation. The plan
contains the format version, install name, VM span, allocation size, and
validated segment records.

`xb_macho_map_validated_dylib_image` does not trust the caller-owned plan.
It reparses the supplied file bytes into a fresh plan, compares all defined
plan fields and segment records, and only then performs allocation and
mapping. A stale, modified, or incompatible plan is rejected before
allocation. The original `xb_macho_map_dylib_image` entry point remains as
a convenience validate-and-map wrapper.

The supported file subset has not broadened: one `LC_ID_DYLIB`,
sectionless `LC_SEGMENT_64` commands, x86_64, bounded page-aligned
non-overlapping ranges, and the existing protections/range rules. Dependency
commands, fixups, exports, symbol tables, initializers, and unknown commands
remain rejected.

## Ownership and release

`xb_macho_unmap_dylib_image` now returns nonzero only when the image
reservation was released. A zeroed image can be released idempotently. If
`VirtualFree` fails, the mapped-image structure is left intact so the caller
retains the allocation handle and can report or retry cleanup.

If a protection or instruction-cache setup operation fails after allocation,
the mapper attempts immediate cleanup. When cleanup succeeds, the result is
the original protection failure and the output is cleared. If cleanup itself
fails, the mapper returns `XB_MACHO_DYLIB_MAP_CLEANUP_FAILED` and preserves
the outstanding mapped-image structure in the output. The caller must not
discard that structure.

## Windows fixture coverage

The MSVC probe checks:

- plan version, install name, segment count, VM bounds, and allocation size;
- rejection of malformed and unsupported fixtures with a cleared plan;
- rejection of a tampered plan before guest allocation;
- successful mapping from a validated plan and the pre-existing segment
  copy/protection/address-translation assertions;
- successful unmapping and safe repeated unmapping of a cleared image; and
- invalid arguments for validation, convenience mapping, and plan mapping.

The test does not force an operating-system `VirtualFree` failure; that
failure path is represented explicitly in the API contract and implementation
but is not claimed as a deterministic CI result.

## Explicit boundary and next dependency

This stage does not integrate the mapper into the runtime transaction yet.
It provides the read-only preflight primitive needed by that adapter. The
mapper still rejects all dependency and fixup load commands, so it cannot
yet load a real framework graph. Symbol lookup, rebases, chained fixups,
import binding, dependency path resolution, TLS/unwind registration,
initializers, Objective-C runtime startup, Darwin services, and AppKit remain
unimplemented. Synthetic fixture success is not evidence that real Xcode
frameworks load or that Xcode starts on Windows.
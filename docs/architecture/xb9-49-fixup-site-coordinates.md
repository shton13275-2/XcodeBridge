# XB9-49: Validate chained fixup site coordinates

## Scope

Adds a coordinate-validation layer for XB9-48 plan entries. It relates each pointer's page-relative offset to the selected Mach-O segment's file and VM extents and to the image-relative offset recorded by starts-in-segment metadata.

## Coordinate model

For a decoded pointer word:

- segment-relative offset = page index × page size + page-relative offset;
- expected file offset = segment file offset + segment-relative offset;
- image-relative VM offset = starts-in-segment segment offset + segment-relative offset.

The image-relative VM offset is metadata only. This stage does not add a slide, derive a process address, or assume that an image is loaded.

## Validation

The mapper checks the segment index and starts metadata, page index, pointer containment within its page, segment file-data extent, segment VM extent, file-offset consistency, and unsigned 64-bit overflow. Invalid locations are reported with distinct statuses rather than silently producing a coordinate.

## Deliberate non-goals

No preferred VM address or runtime address is produced. No pointer is authenticated, relocated, written, or executed. This is still a static validation step before any fixup application design.

## Tests

Synthetic tests cover valid image-relative mapping, file-offset mismatch, page-boundary crossing, page-index range, file and VM segment bounds, missing starts metadata, invalid segment indices, boolean fields, and coordinate overflow.

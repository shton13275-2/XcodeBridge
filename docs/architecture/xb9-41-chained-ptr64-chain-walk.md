# XB9-41: Walk bounded 64-bit chained-pointer links

## Scope

Extends XB9-40 to follow the `next` links for `DYLD_CHAINED_PTR_64` and `DYLD_CHAINED_PTR_64_OFFSET` within each declared page.

## Behavior

- Uses the 4-byte `next` stride defined for 64-bit chained pointers.
- Reads and decodes each 8-byte word along every declared page-start chain.
- Stops at a word whose `next` field is zero.
- Enforces 4 KiB or 16 KiB page sizes and checks every link against both page and segment file bounds.
- Uses a page-size-derived traversal limit to reject malformed chains that do not terminate.

## Validation

Synthetic Mach-O fixtures cover two-word chains, four-byte stride, page-escape rejection, and unsupported page sizes.

## Safety and limitations

Read-only static parsing. This does not resolve imports, calculate relocated pointer targets, apply fixups, modify memory or files, load images, or execute code. ARM64E and other pointer formats remain unsupported by this chain walker. No authentic Xcode.app binary has been validated.

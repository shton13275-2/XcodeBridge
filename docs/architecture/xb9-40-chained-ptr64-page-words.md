# XB9-40: Read 64-bit chained pointer words at page starts

## Scope

Connects decoded page-start metadata to actual file-backed Mach-O segment bytes for pointer formats 2 and 6.

## Behavior

- Maps the starts-in-image segment index to the corresponding parsed Mach-O segment after all load commands have been read.
- Converts each declared page-start offset to a segment-relative and file-relative offset.
- Checks page size, page bounds, segment file bounds, and the backing file range before reading 8 bytes.
- Decodes only the word at each declared chain start and records its raw value and decoded fields.
- Leaves all other pointer formats marked as not processed by this stage.

## Validation

Synthetic thin Mach-O fixtures cover format 2 bind words, format 6 rebase words, and page/segment boundary rejection.

## Safety and limitations

This stage reads only the first 64-bit word at each declared chain start. It does not follow the next field, traverse pointer chains, resolve imports, calculate relocated addresses, apply fixups, write memory or files, load images, or execute code. ARM64E and other pointer formats remain unimplemented. No authentic Xcode.app binary has been validated.

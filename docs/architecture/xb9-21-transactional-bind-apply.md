# XB9-21: Transactional bind application

## Scope

This increment adds a low-level batch applier for already-parsed classic pointer bind intents and caller-supplied resolved addresses. It is not integrated into the Mach-O image loader.

## Atomicity model

1. Validate the image and every segment descriptor against the supplied image buffer.
2. Validate every intent, pointer bind type, symbol/ordinal fields, segment index, and 8-byte destination range.
3. Calculate each final address with checked signed-addend arithmetic.
4. Reject overlapping destinations.
5. Only after all entries pass, write staged values as 64-bit little-endian pointers.

Any reported error occurs before the first image byte is modified. The caller must serialize access to the image while this operation runs; this helper does not provide thread synchronization.

## Exclusions

No symbol lookup, dependency loading, Mach-O mapping, relocation discovery, page protection changes, executable memory, or code execution. The caller supplies all resolved addresses and bounded segment descriptors. Chained fixups and non-pointer bind types remain unsupported.

## Windows fixture coverage

- successful little-endian pointer write;
- later out-of-range destination leaves earlier destinations untouched;
- overlapping destinations rejected atomically;
- signed-addend overflow rejected atomically;
- unsupported bind type rejected atomically;
- invalid segment extent rejected atomically.

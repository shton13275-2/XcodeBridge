# XB9-20: Deterministic fixture symbol resolver

## Scope

This increment resolves symbol requests only against a caller-provided in-memory export table. It is deliberately independent of host DLL loading, filesystem lookup, Mach-O mapping, and guest-memory writes.

## Resolution key and behavior

- Resolution key: exact symbol name plus dependency dylib ordinal.
- Duplicate export keys are rejected, even if their addresses happen to match.
- Missing strong requests fail the complete operation.
- Missing weak requests produce address zero.
- The output array is copied only after all requests validate and resolve.
- Export and request counts are bounded to 256; names are bounded to 255 bytes plus NUL.

## Exclusions

This is a deterministic fixture harness, not a production dyld export-trie parser. It does not parse LC_DYLD_INFO_ONLY, export tries, re-exports, symbol aliases, two-level namespace metadata, flat lookup, weak coalescing, or symbol interposition. It does not map or execute any image.

## Validation

The Windows MSVC workflow compiles with /W4 /WX and tests:
- exact name and ordinal matching;
- missing weak symbol -> zero;
- missing strong symbol -> failure;
- ordinal isolation;
- duplicate export rejection;
- insufficient output capacity.

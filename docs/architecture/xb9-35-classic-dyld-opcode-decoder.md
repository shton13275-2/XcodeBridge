# XB9-35: Classic dyld opcode stream decoder

## Scope

Adds a bounded, read-only decoder for classic Mach-O dyld rebase and bind opcode streams carried by LC_DYLD_INFO and LC_DYLD_INFO_ONLY.

## Decoded streams

- Rebase: records opcode names, immediate operands, and ULEB128 values for segment/offset and rebase-count operations.
- Bind, weak-bind, and lazy-bind: records symbol names, dylib ordinals, addends, segment/offset values, and bind-count operands.
- ULEB128 and SLEB128 readers reject truncation, overlong encodings, and values outside the supported 64-bit range.
- Unknown opcodes and unterminated symbol strings are rejected rather than guessed.

## Safety boundary

The decoder only interprets stream syntax and emits metadata. It does not calculate target addresses, write pointers, resolve symbols, map images, load libraries, or execute code. Lazy-bind DONE markers are retained as stream separators.

## Validation

Synthetic tests cover representative rebase/bind opcodes, symbol extraction, signed addends, truncated and overflowing LEB128 values, and unsupported opcodes.

## Limitations

This stage does not decode chained-fixup pointer formats or starts-in-image records, and it does not establish compatibility with an authentic Xcode.app. Synthetic fixtures are not a substitute for testing against real Apple binaries.

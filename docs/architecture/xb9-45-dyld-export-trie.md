# XB9-45: Read-only dyld export trie parser

## Scope

Adds bounded parsing of dyld export trie data from both `LC_DYLD_EXPORTS_TRIE` and the export stream in `LC_DYLD_INFO` / `LC_DYLD_INFO_ONLY`.

## Parsed metadata

- Export symbol names reconstructed from NUL-terminated UTF-8 edge fragments.
- Symbol kind, weak-definition and static-resolver flags.
- Regular and absolute/thread-local address terminals.
- Re-export library ordinal and imported symbol name.
- Stub and resolver offsets for stub-and-resolver terminals.
- Unknown flag bits preserved separately for forward compatibility.

## Validation and limits

Synthetic tests cover regular exports, re-exports, stub/resolver terminals, both load-command sources, invalid offsets, cycles, malformed terminal payloads, invalid edges, and node limits. Traversal is bounded by a maximum depth of 512 and a configurable node-visit limit.

## Safety and limitations

Read-only metadata parsing. It does not load dylibs, resolve ordinals, map export offsets to live addresses, invoke resolvers, apply fixups, or execute code. Export trie nodes are traversed only within the supplied byte range. No authentic Xcode.app binary has been validated.

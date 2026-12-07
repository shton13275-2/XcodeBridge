# XB9-33: ARM64 Mach-O metadata reader

## Goal

Extend the existing disk-backed Mach-O metadata reader so it can select either x86_64 or arm64 from a thin file or FAT/FAT64 universal container.

## API and CLI

- The existing reader API remains source-compatible and continues to select x86_64.
- A new architecture-aware API accepts x86_64 or arm64 CPU types.
- The `macho_inspect` CLI and recursive `macho_bundle_scan` accept `--arch arm64` or `--arch x86_64`; omitting the option preserves the x86_64 default.
- Universal slice selection validates the full architecture table and rejects duplicate matching slices.
- The metadata parser accepts both supported 64-bit CPU types.

## Validation

Windows CI builds synthetic arm64 and x86_64 thin files and a FAT container containing both architectures. It checks thin selection, universal selection, slice offsets, and a missing-architecture result, then checks both the single-file CLI and recursive bundle scanner for arm64.

## Limitations

This change adds metadata inspection only. It does not implement arm64 instruction decoding, relocations, symbol binding, code signing, dyld behavior, or execution. A successful arm64 metadata parse does not imply Xcode can run on Windows.
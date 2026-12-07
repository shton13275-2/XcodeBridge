# XB9-19: Bounded dyld dependency and symbol-binding plan

## Status

Design stage only. This document defines the next implementation boundary after XB9-18. It does not claim that dyld binding or dylib loading is implemented.

## Current implementation status

- Dependency metadata parser: implemented in `runtime/windows/macho_dylib_metadata.c`; Windows MSVC fixture job passed.
- Classic bind-stream parser: bounded metadata-only subset implemented in `runtime/windows/macho_bind_stream.c`; current scope and fixture coverage are enforced by the same Windows workflow.
- Neither parser loads dylibs, resolves symbols, or writes guest pointers.

## Verified starting point

The XB9-17 shared Windows loader currently accepts a deliberately small x86_64 `MH_EXECUTE` subset:

- `LC_SEGMENT_64`, `LC_MAIN`, and optional `LC_DYLD_INFO_ONLY`.
- Classic in-image `REBASE_TYPE_POINTER` operations only.
- No sections, imports, exports, dylibs, bind streams, chained fixups, or initializers.
- A 64 MiB maximum aggregate VM span and no initial writable-plus-executable segment protection.

XB9-18 adds rejection fixtures for writable-plus-executable initial permissions and oversized VM spans. All parsing and validation must continue to complete before guest memory allocation.

## Goal of the next implementation

Introduce a separate, testable path from a Mach-O import reference to a resolved address without pretending that a Windows DLL is an Apple dylib. The first implementation must remain fixture-driven and must not load arbitrary third-party binaries.

The work is split into independently reviewable increments:

1. **Dependency-command inventory**
   - Recognize `LC_LOAD_DYLIB` and `LC_ID_DYLIB` in a metadata-only parser.
   - Validate command sizes, string offsets, NUL termination, and bounded install-name length.
   - Preserve the install name and compatibility/current version fields as data.
   - Do not open paths, search the host filesystem, or load a dependency in this increment.
2. **Bind-stream parser**
   - Parse only explicitly supported classic bind opcodes.
   - Bound every ULEB read, symbol string, ordinal, segment index, segment offset, and total bind count.
   - Reject unsupported special ordinals, symbol flags, bind types, threaded/chained formats, and malformed termination.
   - Produce an immutable list of bind intents; do not write pointers while parsing.
3. **Deterministic symbol resolver**
   - Resolve fixture symbols only from an explicit in-memory export table supplied by the test harness.
   - Define duplicate-name, missing-symbol, ordinal, and weak-symbol behavior.
   - Keep symbol lookup separate from image mapping and Windows API calls.
4. **Transactional bind application**
   - Validate every destination and resolved target before applying any bind.
   - Apply pointer writes only while the image is writable, then restore final page protections.
   - Ensure any failure unloads the complete image and leaves the public output structure zeroed.
5. **Multi-image loading**
   - Add only after the preceding parser and resolver tests are stable.
   - Model dependency identity and initialization order explicitly; do not assume Windows DLL search rules equal dyld semantics.

## Required invariants

- No guest allocation before complete file, command, rebase, bind, and target validation for the supported subset.
- No path-based dependency loading in the metadata and bind-parser stages.
- No writable-plus-executable initial mapping.
- Explicit upper bounds for image span, command count, dependency count, symbol length, bind count, and recursion/iteration.
- No silent fallback for unsupported opcodes or unresolved strong imports.
- Every negative fixture must prove rejection before allocation.
- The public API must distinguish malformed input from a valid but unsupported Mach-O feature.

## Fixture and CI plan

Add synthetic fixtures for:

- A valid dependency load command with a bounded install name.
- Unterminated and out-of-range dependency strings.
- Truncated bind ULEB values and unterminated symbol names.
- Unsupported bind opcode, ordinal, symbol flag, and bind type.
- A valid pointer bind to a known synthetic export.
- Missing strong symbol and explicitly weak unresolved symbol.
- Duplicate bind destinations and out-of-range destinations.

The Windows workflow must compile with MSVC `/W4 /WX`, run all positive and negative fixtures, and record whether each malformed fixture was rejected before guest allocation. Python fixture tests should independently verify byte layouts and expected parser outcomes.

## Explicit non-goals and compatibility boundary

This plan does not provide Darwin process startup, `dyld` equivalence, Objective-C/Swift runtime compatibility, Foundation, AppKit, CoreGraphics, code signing, entitlements, Mach IPC, or Xcode.app execution. A synthetic symbol resolver is not evidence of Apple ABI compatibility.

Do not download, copy, cache, or commit Apple SDKs, Xcode packages, Apple framework binaries, private Apple headers, or third-party source as part of these stages. Any future SDK-dependent work remains subject to the project's existing documented distribution and licensing gate.

## Exit criteria

XB9-19 is complete only when the dependency metadata parser and bind-stream parser have deterministic fixture coverage, all malformed cases fail before allocation, the Windows MSVC workflow passes, and the implementation documentation accurately lists the supported opcode subset and exclusions.

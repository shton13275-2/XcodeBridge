# XB9-17: Shared Windows Mach-O loader core

## Purpose

XB9-14 through XB9-16 proved narrow mapping, entry, and classic pointer-rebase behaviors using separate test-only programs. XB9-17 introduces the first reusable Windows loader module under `runtime/windows/`, then exercises it against the XB9-16 synthetic fixtures.

This stage is an experimental loader foundation, not a macOS compatibility runtime. It does not load arbitrary downloaded binaries and must not be treated as safe for untrusted Mach-O input.

## Files

- `runtime/windows/macho_loader_core.h`: public bounded loader API and result structure.
- `runtime/windows/macho_loader_core.c`: common parser, validator, image mapper, classic rebase interpreter, page-protection setup, and unload/address helpers.
- `tests/xb9/windows_macho_loader_core_probe.c`: Windows integration probe using the shared module.
- `.github/workflows/xb9-windows-macho-loader-core.yml`: MSVC build, fixture execution, and evidence artifact workflow.

## Supported subset

The module currently accepts only:

- 64-bit little-endian x86_64 `MH_EXECUTE`.
- `LC_SEGMENT_64` commands with no sections, page-aligned segment addresses/sizes/file offsets, bounded file ranges, non-overlapping VM ranges, and supported memory protections.
- One `LC_MAIN` entry whose file offset resolves into an executable segment.
- Optional `LC_DYLD_INFO_ONLY` containing only a bounded classic pointer-rebase stream.
- `REBASE_TYPE_POINTER`, `SET_SEGMENT_AND_OFFSET_ULEB`, `DO_REBASE_IMM_TIMES`, `DO_REBASE_ULEB_TIMES`, and `DONE`.
- At most `XB_MACHO_MAX_FIXUPS` fixups, each uniquely located in a file-backed segment and targeting an executable segment in the same image.
- No writable-and-executable segment mappings, and a maximum total VM span of 64 MiB.

The loader validates the supported image and all rebase operations before allocating guest memory. It then maps the image into a Windows allocation, copies file-backed segment contents, applies image-slide fixups, changes gaps to no-access, and applies each segment's final page protection.

## CI evidence expected

The workflow reuses the synthetic multi-rebase fixture set:

- `valid.macho`: the shared loader maps the image, applies three fixups, and enters two controlled stubs returning 42 and 43.
- `bad-offset.macho`: rejected before guest allocation.
- `truncated-uleb.macho`: rejected before guest allocation.
- `bad-target.macho`: rejected because the pointer target is not executable.
- `bad-protection.macho`: rejected because the initial segment permissions request write plus execute.
- `oversized-span.macho`: rejected because the aggregate VM span exceeds the loader's 64 MiB bound.

The Windows workflow must compile with MSVC `/W4 /WX`, execute all fixtures, emit `XB9_17_WINDOWS_MACHO_LOADER_CORE_OK`, and upload the observation and fixture manifest.

## Explicit non-goals

This is not general dyld and does not implement symbol binding, exports, chained fixups, dylib loading, two-level namespace resolution, lazy binding, TLS/TLV, initializers, Darwin process startup, Mach IPC, Objective-C/Swift runtime, Foundation, AppKit, CoreGraphics, or Xcode. The test entry uses a deliberately simple zero-argument x86_64 stub and is not a Darwin `main` or `LC_MAIN` startup ABI implementation.

The current implementation is a reusable Windows test foundation only. Passing this workflow does not demonstrate that Xcode.app or a normal macOS application can run on Windows.

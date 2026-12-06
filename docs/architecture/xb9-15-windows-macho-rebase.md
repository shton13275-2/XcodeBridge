# XB9-15: Windows Mach-O in-image pointer rebase

## Purpose

Extend the XB9-14 test-only mapping spike by applying exactly one classic dyld pointer rebase to a synthetic x86_64 Mach-O image. The test checks that the pointer is adjusted from the preferred image address to the actual Windows mapping address before the image entry is called.

This is not a general Mach-O loader, dyld implementation, or support for arbitrary input binaries.

## Public format references

Command structures and constants are checked against Apple's public XNU Mach-O loader header at the pinned revision used by XB9-14:

- Apple XNU mach-o/loader.h, pinned revision: https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/EXTERNAL_HEADERS/mach-o/loader.h

Rebase opcode meanings and segment-offset validation are cross-checked against Apple's public dyld source:

- Apple dyld MachOAnalyzer rebase opcode processing: https://github.com/apple-oss-distributions/dyld/blob/main/common/MachOAnalyzer.cpp
- Apple dyld MachOFile linkedit/rebase metadata handling: https://github.com/apple-oss-distributions/dyld/blob/main/common/MachOFile.cpp
- Apple dyld UnsafeHeader load-command size validation: https://github.com/apple-oss-distributions/dyld/blob/main/mach_o/UnsafeHeader.cpp

The fixture uses LC_DYLD_INFO_ONLY, dyld_info_command, REBASE_TYPE_POINTER, REBASE_OPCODE_SET_SEGMENT_AND_OFFSET_ULEB, REBASE_OPCODE_DO_REBASE_IMM_TIMES, and REBASE_OPCODE_DONE. Only one exact fixup sequence is accepted.

No Apple SDK, Xcode package, Apple framework binary, private header, or third-party source is used.

## Fixture contract

tests/xb9/generate_macho_rebase_fixture.py creates three synthetic files:

| Fixture | Rebase data | Expected result |
|---|---|---|
| valid.macho | One pointer rebase at __DATA offset 0 | Adjust pointer, verify it targets mapped __TEXT entry, then return 42 |
| rebase-out-of-range.macho | Pointer rebase offset equals __DATA size | Reject before allocation |
| rebase-truncated-uleb.macho | ULEB128 value has no terminating byte | Reject before allocation |

The image is 16 KiB and contains exactly three contiguous segments:

- __TEXT: file offset 0, VM address 0x100000000, size 0x2000, read/execute.
- __DATA: file offset 0x2000, VM address 0x100002000, size 0x1000, read/write.
- __LINKEDIT: file offset 0x3000, VM address 0x100003000, size 0x1000, read-only.

The __DATA pointer initially contains 0x100001000, pointing to the synthetic __TEXT entry at file offset 0x1000. The valid rebase stream is:

- 0x11: set rebase type to pointer;
- 0x21 0x00: select segment index 1 (__DATA) and ULEB128 offset 0;
- 0x51: perform exactly one rebase;
- 0x00: terminate the stream.

The probe computes the image-relative pointer target and writes the corresponding address in the allocated mapping. This is equivalent to adding the image slide for this controlled in-image pointer. The result must equal mapped_base + 0x1000.

## Windows probe behavior

tests/xb9/windows_macho_rebase_probe.c is compiled with MSVC /W4 /WX. Before allocation it validates:

1. Exact file size, Mach-O magic, MH_EXECUTE, and x86_64 CPU type/subtype.
2. Exactly three expected LC_SEGMENT_64 commands, one LC_DYLD_INFO_ONLY, and one LC_MAIN.
3. Segment names, VM/file ranges, and expected protections.
4. Rebase stream file bounds and absence of bind, weak-bind, lazy-bind, and export streams.
5. Entry offset and exact six-byte test instruction sequence.
6. Rebase opcode sequence, ULEB128 termination/overflow, segment index, writable-data bounds, and original in-image pointer target.

Only after validation does the probe allocate memory. The mapping starts read/write; it applies the single rebase, changes __TEXT to read/execute, keeps __DATA read/write, changes __LINKEDIT to read-only, flushes the instruction cache, verifies the relocated pointer, calls the fixed no-argument entry, and releases the mapping.

Both malformed fixtures must report invalid_rebase with allocation_attempted=false. The valid fixture must report executed, return 42, and show that the pointer equals the mapped entry address. Success marker: XB9_15_WINDOWS_MACHO_REBASE_OK.

## Python tests

Run:

    python -m unittest discover -s tests -p test_generate_macho_rebase_fixture.py -v

Tests cover the header and command sizes, three segment names, LC_DYLD_INFO_ONLY metadata, preferred pointer value, exact rebase opcodes, malformed encodings, ULEB128 boundaries, manifest, and SHA-256 digests.

## CI

Workflow: .github/workflows/xb9-windows-macho-rebase.yml

Runner: windows-2025, x64 MSVC. The workflow generates fixtures, runs focused Python tests, compiles the probe with warnings treated as errors, executes positive and negative cases, requires the success marker, and uploads synthetic evidence only.

## Explicit limitations

A pass proves only this exact synthetic x86_64 Mach-O subset on the tested Windows runner. It does not prove general dyld opcode compatibility, chained fixups, binds, dylibs, @rpath, arbitrary segment placement, general ASLR, Darwin process startup, Mach IPC, Apple Objective-C/Swift ABI, Foundation, AppKit, CoreGraphics, Metal, code signing, sandboxing, or Xcode IDE launch.

No Apple SDK, Xcode package, Apple framework binary, or private Apple component is downloaded, installed, cached, or uploaded.


## Validation result

Verified on Windows 2025 x64 in GitHub Actions run [#47609852251](https://github.com/actions/runs/47609852251), job ID `145956787543`, head `e5d48f2adedc3e470b6d808475a3515163c4dab7`:

- Valid fixture: `status=executed`, return value `42`, memory allocation attempted.
- The reported rebased pointer matched the mapped entry address.
- Out-of-range rebase offset: `invalid_rebase`, rejected before allocation.
- Truncated ULEB128: `invalid_rebase`, rejected before allocation.
- Success marker: `XB9_15_WINDOWS_MACHO_REBASE_OK`.
- Evidence artifact: [#15970578667](https://github.com/actions/runs/47609852251/artifacts/15970578667).

The full Python test job in run [#47609852266](https://github.com/actions/runs/47609852266) passed **138 tests**, including all six XB9-15 fixture tests. These results validate only the synthetic fixture contract described above.

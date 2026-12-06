# XB9-14: Windows Mach-O entry feasibility spike

## Purpose

Prove the first missing end-to-end loader operation identified by XB9-13: map a strictly controlled x86_64 Mach-O executable into Windows memory and enter its `LC_MAIN` location.

This is a test-only feasibility spike. It is not a general-purpose Mach-O loader and must not accept arbitrary user-supplied binaries.

## Apple format reference

The format structures and constants are checked against Apple's public XNU Mach-O header at pinned commit `f6217f891ac0bb64f3d375211650a4c1ff8ca1ea`:

- [mach-o/loader.h — mach_header_64, segment_command_64, LC_MAIN, entry_point_command](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/EXTERNAL_HEADERS/mach-o/loader.h)

Relevant format facts used by the fixture:
- A 64-bit Mach-O header contains the CPU type, file type, load-command count, and load-command byte size.
- `LC_SEGMENT_64` describes the segment's VM address/size, file offset/size, and protection flags.
- `LC_MAIN` is used with `MH_EXECUTE`; its `entryoff` identifies the file offset of `main()` in `__TEXT`.
- The first segment of executable images includes the Mach-O header and load commands.

The test does not use private Apple headers, Apple SDKs, Apple frameworks, or Xcode.

## Fixture contract

`tests/xb9/generate_minimal_macho_fixture.py` creates three synthetic files using Python's standard library only.

| Fixture | Mach-O contents | Expected result |
|---|---|---|
| `valid.macho` | x86_64, `MH_EXECUTE`, one `__TEXT` segment, one `LC_MAIN`, no imports | Map and enter; return 42 |
| `wrong-architecture.macho` | Same structure, but ARM64 CPU type | Reject before memory allocation |
| `entry-out-of-range.macho` | x86_64, but `LC_MAIN.entryoff` is outside the segment | Reject before memory allocation |

The valid file is exactly 8 KiB and is mapped at an arbitrary Windows allocation base; this is safe only for this fixture because the entry contains no absolute addresses or relocations. The segment's maximum and initial protections are both read/execute. Its entry bytes are `B8 2A 00 00 00 C3`, equivalent to the x86_64 instruction sequence `mov eax, 42; ret`. The entry takes no arguments, does not access the stack, and has no external references. This deliberately avoids claiming general Darwin/Windows calling-convention compatibility.

The synthetic image contains:
- one 64-bit little-endian Mach-O header;
- exactly two load commands: `LC_SEGMENT_64` and `LC_MAIN`;
- one page-aligned `__TEXT` segment;
- no sections, imports, dylibs, relocations, chained fixups, symbol table, Objective-C metadata, Swift metadata, or Apple framework dependencies.

## Windows probe behavior

`tests/xb9/windows_macho_entry_probe.c` accepts only these generated fixtures and performs the following checks before allocation:

1. Exact file size and 64-bit little-endian Mach-O magic.
2. `MH_EXECUTE` file type and x86_64 CPU type.
3. Exact load-command count/size and bounded command traversal.
4. Exactly one expected `__TEXT` segment and one `LC_MAIN`; unknown commands are rejected.
5. Segment file/VM ranges, alignment, protections, overflow, and file bounds.
6. Entry offset inside the mapped segment and exact expected six-byte fixture code.

For the valid fixture, the probe:
- allocates the segment with `VirtualAlloc` as read/write memory;
- copies the validated image bytes;
- changes the segment to read/execute using `VirtualProtect` (it does not leave memory writable and executable);
- calls `FlushInstructionCache`;
- invokes the zero-argument entry function and records its return value;
- releases the mapping with `VirtualFree`.

The wrong-architecture and out-of-range-entry fixtures must be rejected before any memory allocation. The test emits `XB9_14_WINDOWS_MACHO_ENTRY_OK` only if all three outcomes match the contract.

## Python tests

`tests/test_generate_minimal_macho_fixture.py` validates the fixture header, command layouts, entry offset, expected machine code, negative fixture variants, manifest, and SHA-256 values.

Run locally with:

```powershell
python -m unittest discover -s tests -p test_generate_minimal_macho_fixture.py -v
```

The repository's normal Python CI also discovers this test through `python -m unittest discover -s tests -v`.

## CI

Workflow: `.github/workflows/xb9-windows-macho-entry.yml`

Runner: `windows-2025`, x64 MSVC.

The workflow:
1. Generates the three synthetic Mach-O fixtures.
2. Compiles the bounded C loader probe with MSVC.
3. Executes positive and negative fixtures.
4. Requires `XB9_14_WINDOWS_MACHO_ENTRY_OK`.
5. Uploads the fixture manifest, fixtures, executable, and observation log.

The artifact contains synthetic test data only. No Apple SDK, Xcode package, Apple framework binary, or private Apple component is downloaded, installed, cached, or uploaded.

## First Windows attempt — classification correction

The first Windows attempt compiled the C probe and successfully mapped and executed the valid synthetic image; it returned exactly `42`. The out-of-range entry fixture was also rejected before allocation. The workflow failed only because the wrong-architecture fixture was classified as `invalid_macho`: the x86_64 subtype check ran before the CPU type classification, so the ARM64 fixture's subtype value was rejected as a generic header error.

The probe now classifies a non-x86_64 CPU type or subtype as `unsupported_architecture`, separately from malformed Mach-O structure. The negative fixture remains required to be rejected before memory allocation. A fresh Windows run is pending.

## Python fixture-test correction

The first full Python test run found one test-only defect: the segment-name assertion used the two-character byte sequence backslash-plus-zero instead of a null byte when stripping the fixed-width Mach-O name field. The generated fixture and Windows execution were already correct. The assertion now uses a single null-byte escape; a fresh full Python test run is required before marking the suite green.

## Validation result

**Verified pass:**
- Latest verified Windows workflow [run #47607838229](https://github.com/actions/runs/47607838229), job ID `145950416312`, head `a5925cf8d2ae09983ec87fc0dcb26a077ffb7a1a`.
- The valid image was mapped and entered; result: `status=executed`, `return=42`, `allocation_attempted=true`.
- The ARM64 fixture was rejected as `unsupported_architecture` with `allocation_attempted=false`.
- The out-of-range entry fixture was rejected as `invalid_entry` with `allocation_attempted=false`.
- The workflow emitted `XB9_14_WINDOWS_MACHO_ENTRY_OK` and uploaded [artifact #15970545139](https://github.com/actions/runs/47607744176/artifacts/15970545139).
- Full Python unit suite [run #47607838219](https://github.com/actions/runs/47607838219) passed; it ran 132 tests, including the four new fixture tests.

This verifies the exact synthetic x86_64 Mach-O subset on the tested Windows runner. It does not establish a general Mach-O loader or Apple application compatibility.

## Validation status

**Satisfied for the bounded fixture contract.** The stage passed the following requirements:
- Python fixture tests pass;
- the Windows C probe compiles with warnings treated as errors;
- the valid fixture returns exactly 42;
- both negative fixtures are rejected before allocation;
- the success marker is present;
- the evidence artifact is uploaded.

A green workflow alone is insufficient if the structured observations do not match these expected outcomes.

## Explicit limitations

A passing result proves only that this test runner can map and enter this exact synthetic x86_64 Mach-O subset on the tested Windows runner.

It does not establish:
- general Mach-O loader correctness;
- relocation, rebasing, symbol binding, dyld, dylib loading, or `@rpath`;
- a general Darwin process-startup stack or argument/environment ABI;
- arbitrary x86_64 Darwin/Windows ABI interoperability;
- ARM64 execution or CPU translation;
- Objective-C/Swift runtime compatibility;
- Mach IPC, Darwin system calls, Foundation, CoreFoundation, AppKit, CoreGraphics, Metal, or other frameworks;
- code signing, sandboxing, macOS services, or Xcode launch.

## Next gate

Only after this bounded fixture passes should the next stage add one new format capability at a time. The first candidate is a single in-image rebase or local-symbol call fixture; do not add dylib graphs, Objective-C, or framework dependencies to this minimal test.

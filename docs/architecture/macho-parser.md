# Mach-O Parser Design

## Status

- Stage: XB3-C
- Status: XB3-A/B/C implementation passed GitHub Actions CI
- Execution: Not supported. This component only inspects file metadata.
- Host: Windows 11 and Linux/WSL2 (Python 3.11+)

## Purpose

Provide a portable, read-only parser for Mach-O binaries. The parser is the first validation layer for XcodeBridge; it is not a Mach-O loader, dynamic linker, macOS runtime, or executable emulator.

## Supported input formats

- Thin 32-bit Mach-O, little- and big-endian
- Thin 64-bit Mach-O, little- and big-endian
- Universal/FAT binaries with 32-bit or 64-bit architecture records

The parser reports CPU type/subtype, file type, header flags, load-command metadata, segments, dylib dependencies, rpaths, and selected build-version metadata.

## Safety and validation rules

1. Treat input files as untrusted data.
2. Never map executable segments into memory or execute file contents.
3. Validate every offset, size, count, and string boundary before reading.
4. Reject truncated headers, invalid load-command sizes, out-of-file ranges, section data outside its containing segment, overlapping FAT slices, and malformed FAT tables with a typed parse error.
5. Enforce configurable limits for load-command count and FAT architecture count.
6. Decode names as UTF-8 with replacement; never trust embedded paths as filesystem instructions.
7. Do not follow @rpath, @loader_path, or absolute dependency paths. Report them only.
8. Code signatures are not verified by this parser.

## Architecture

- xcodebridge.macho: pure-Python parser using only the standard library.
- Thin-image parsing: header, load commands, segment and section metadata, symbol and string tables, dylib names, rpaths, build-version commands.
- FAT parsing: architecture table validation and bounded extraction of each embedded thin-image slice.
- CLI: python -m xcodebridge.macho <path>, emitting JSON metadata and a non-zero exit code on parse errors.

## Explicit non-goals

- Loading or executing Mach-O code
- Implementing dyld, symbol binding, relocations, chained fixups, or shared-cache handling
- Resolving or loading dynamic libraries
- Verifying Apple code signatures
- Circumventing Apple platform, licensing, or signing requirements

## Validation

Unit tests use synthetic byte fixtures generated in the test suite. They cover thin 32/64-bit images, endianness, FAT32/FAT64 records, dylib names, section metadata, symbol tables, malformed offsets, out-of-file segment ranges, section ranges outside their parent segment, overlapping FAT slices, truncated data, and invalid command sizes. No Apple binaries are required for the test suite.

## XB3-C additions

- File-backed section ranges must be contained within the file range declared by their parent segment, in addition to being inside the input file.
- FAT architecture slices are checked for overlap with earlier slices before parsing.
- Added malformed-input tests for both boundary conditions.
- These checks remain metadata-only and do not load or execute binary contents.

## Reproducible LLVM comparison bundle

The repository includes `scripts/compare_macho_llvm.py`. It runs the read-only XcodeBridge parser and LLVM `llvm-readobj` against the exact same input file, then writes a JSON bundle containing:

- Input file path, byte size, and SHA-256 digest (to identify the exact sample)
- XcodeBridge parser JSON or its parse error
- LLVM version output, command line, exit code, standard output, and standard error
- A review checklist for fields that can be compared manually

The helper uses the LLVM Mach-O inspection options `--file-header`, `--sections`, `--symbols`, `--macho-segment`, and `--macho-version-min`. LLVM 23.1 documentation lists these Mach-O options; it does not list `--macho-target-triple`, and the actual LLVM 23.1.6 run rejected that option. The unsupported option has therefore been removed from the comparison command. See the [LLVM 23.1 llvm-readobj guide](https://releases.llvm.org/23.1.0/docs/CommandGuide/llvm-readobj.html).

Run from the repository root after installing Python 3.11+ and making `llvm-readobj` available on PATH:

```powershell
$env:PYTHONPATH = "src"
python scripts/compare_macho_llvm.py .\path\to\sample.dylib --output .\comparison-report.json
```

Linux / WSL2:

```bash
PYTHONPATH=src python scripts/compare_macho_llvm.py ./path/to/sample.dylib --output ./comparison-report.json
```

If LLVM is installed under a non-default name or path, pass `--llvm-readobj /path/to/llvm-readobj`. The helper never executes the Mach-O input; it only reads it through XcodeBridge and asks LLVM's inspection utility to report metadata.

**Important:** the JSON bundle is evidence collection, not an automatic parity verdict. A zero exit code from both tools does not prove that their parsed values match. A reviewer must compare the fields and record mismatches. Use a legally obtained Apple-produced Mach-O sample whose provenance and redistribution terms are clear.

## Automated macOS cross-check

The workflow `.github/workflows/macho-llvm-cross-check.yml` is configured to:

1. Run on a GitHub-hosted macOS runner.
2. Compile `tests/fixtures/llvm_cross_check.c` into an ARM64 macOS Mach-O object using the runner's Apple Clang toolchain.
3. Run the comparison helper against that exact object using `llvm-readobj`.
4. Print the JSON evidence report and upload the object plus report as a workflow artifact.

The first comparison attempt successfully generated a genuine ARM64 Mach-O object with Apple Clang and XcodeBridge parsed it successfully. LLVM 23.1.6 then rejected the unsupported `--macho-target-triple` option before performing the inspection. The helper and this documentation have been corrected to use the options supported by LLVM 23.1. The next workflow run must confirm that LLVM inspection succeeds and produce a report for manual field-by-field review. This is a compiler-generated test object, not a binary shipped by Apple and not an Xcode application.

## Next steps

1. Rerun the macOS cross-check workflow with the corrected LLVM option list.
2. Review header, segment, section, symbol, and deployment-target metadata; record mismatches and unsupported fields.
3. Add representative real-world Mach-O fixtures only when their provenance and redistribution terms are clear.
4. Only after parser reliability is established, design a separate, non-executing dyld metadata analyzer.

A cross-tool comparison against a real Apple-produced binary has not yet been performed. The helper makes that experiment reproducible, but synthetic fixtures and successful tool exit codes do not establish full compatibility with real-world Mach-O files.

## Initial CI result

- GitHub Actions workflow: Python tests
- Run ID: 46896891384
- Result: success (all unit-test steps completed successfully)
- Tested commit: 68fe35ac9f1628bbb821c930739e7a832213f818

The test suite passed in the GitHub-hosted Ubuntu / Python 3.11 environment, including the 32-bit big-endian and FAT64 fixtures. This does not yet establish compatibility with real-world Apple binaries or Windows execution.

## XB3-B additions

- Parse `LC_SYMTAB` metadata and bounded 32-bit / 64-bit nlist entries.
- Resolve symbol names only inside the file's declared string-table range.
- Parse section metadata nested in `LC_SEGMENT` and `LC_SEGMENT_64`.
- Validate segment file ranges and non-zero-fill section file ranges against the input slice.
- Section and symbol data are reported as metadata only; no symbol is resolved to executable code and no file content is run.

The section parser intentionally reports raw section flags and does not interpret relocation records or apply fixups. Symbol types and descriptions are exposed as numeric fields to avoid implying semantic validation.

## CI validation history

- XB3-A/B commit `ec7c71d0ec94057f6678fea1d6b2e1700a33d218`: GitHub Actions run `46989569427` completed successfully; the `tests` job and `Run unit tests` step both report success.
- XB3-C commit `0e0f5f77302d1dcfebf32be3f724cbd1559a9719`: push run `46989946566` and pull-request run `46989950935` both completed successfully; both `tests` jobs and their `Run unit tests` steps report success.

These results establish that the synthetic unit-test suite passes in GitHub-hosted Ubuntu with Python 3.11. They do not establish Windows runtime behavior or compatibility with real Apple-produced Mach-O binaries.

# Mach-O Parser Design

## Status

- Stage: XB3-E complete; XB4 research started
- Status: XB3-A/B/C parser hardening and automatic LLVM comparison validated on CI; XB3-D architecture-aware dependency inventory, FAT-slice matching, ambiguity reporting, and cycle detection implemented; XB3-E structural validation implemented. All 42 Python tests passed on run 47002813227, and the follow-up LLVM cross-check run 47002813122 completed successfully with supported fields matched for the thin ARM64 fixture.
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

The helper now normalizes and compares header CPU type/subtype and file type, section metadata, symbol metadata, segment ranges, and build-version fields when LLVM exposes them. Each field is reported as matched, mismatch, or unsupported. The overall status is matched, mismatch, partial, or not-run. A partial result is not proof of full parser parity. Automatic field comparison currently supports thin Mach-O files; FAT images are parsed but are not yet automatically compared slice-by-slice. The comparison is a validation aid, not a complete Mach-O conformance proof. Use legally obtained Apple-produced samples only when their provenance and redistribution terms are clear.

## Automated macOS cross-check

The workflow `.github/workflows/macho-llvm-cross-check.yml` is configured to:

1. Run on a GitHub-hosted macOS runner.
2. Compile `tests/fixtures/llvm_cross_check.c` into an ARM64 macOS Mach-O object using the runner's Apple Clang toolchain.
3. Run the comparison helper against that exact object using `llvm-readobj`.
4. Compare normalized fields and fail the validation step if a mismatch is detected or a required field is unsupported.
5. Print the JSON comparison report and upload the object plus report as a workflow artifact.

The first comparison attempt successfully generated an ARM64 Mach-O object with Apple Clang and XcodeBridge parsed it, but LLVM 23.1.6 rejected the unsupported `--macho-target-triple` option. That option was removed. The next run successfully installed LLVM 23.1.6, generated the ARM64 fixture, and ran both inspection tools. Its normalized comparison matched the header, sections, symbols, and build-version fields, but exposed a segment-name extraction bug: LLVM prints an empty `Name:` followed by `Size:`, and the helper's whitespace expression crossed the line boundary and treated `Size: 872` as the name. The parser now restricts whitespace around this field to spaces and tabs, and a regression test covers the empty-name case. The subsequent macOS cross-check passed: the normalized header, sections, symbols, segments, and build-version fields matched for the compiler-generated thin ARM64 fixture. The workflow validates that the comparison status is `matched`; any `mismatch` or `partial` result fails the cross-check. The fixture is compiler-generated, not a binary shipped by Apple and not an Xcode application. This result validates only the supported fields for this fixture; it is not a complete Mach-O conformance proof.

## XB3-D: Static dependency inventory

The `xcodebridge.dependencies` module inventories dylib dependencies from an explicit list of Mach-O files. It reports each parsed slice, CPU type/subtype, `LC_ID_DYLIB` install name, rpaths, and load dependencies. It distinguishes exact matches, architecture mismatches, ambiguous matches, candidate-only `@rpath` basename matches, and system dependencies. It also reports strongly connected components formed by confirmed exact-match edges as `dependency_cycles`; this is static graph analysis only.

Resolution is deliberately conservative:

- Exact `LC_ID_DYLIB` install-name matches are resolved only among the explicitly supplied input files and only when CPU type/subtype match.
- If an exact install-name exists only for another CPU type/subtype, the edge is reported as `architecture_mismatch`.
- Multiple exact install-name matches for the same architecture are reported as `ambiguous` rather than selecting one.
- A unique basename match for an `@rpath` dependency is reported as candidate-only; rpath search order is not evaluated.
- Dependency cycles are reported only when their edges were resolved by exact install-name and architecture matches. Candidate-only, unresolved, system, ambiguous, and architecture-mismatched edges are excluded from cycle detection.
- `/usr/lib/` and `/System/Library/` paths are classified as system dependencies but are not opened.
- `@loader_path` and `@executable_path` are not expanded.
- No directory scanning, filesystem traversal from embedded paths, library loading, or code execution occurs.

Run the analyzer with an explicit set of inputs:

```bash
PYTHONPATH=src python -m xcodebridge.dependencies ./App ./libExample.dylib --output ./dependencies.json
```

This is an inventory of static load-command metadata, not a dyld implementation and not proof of runtime loadability. FAT input files are analyzed slice-by-slice, and architecture matching is performed independently for each source slice.


## XB3-E: Adversarial parser validation

XB3-E strengthens validation of malformed and boundary-case metadata without adding loading or execution behavior:

- Load-command sizes must be at least the fixed command header size and be four-byte aligned.
- Section alignment exponents are bounded, and section virtual-address ranges must fit within the containing segment's virtual-memory range for both 32-bit and 64-bit segment commands.
- FAT32 and FAT64 architecture records must use a supported alignment exponent; each slice must be non-empty and its file offset must satisfy the declared alignment.
- FAT64 architecture records must have a zero reserved field.
- Parser resource-limit arguments are validated before parsing begins, including the file-size limit used by the file-reading entry point.
- Duplicate `LC_SYMTAB` commands are rejected rather than silently replacing earlier symbol-table metadata.

The synthetic test suite adds cases for each condition, including 32-bit section metadata, duplicate symbol-table commands, and invalid file-size limits. The dependency-analysis fixtures were also corrected to pad dylib load-command strings to the required four-byte command boundary. GitHub Actions run 47001349945 completed successfully with 39 tests. The follow-up XB3-E expansion, including 32-bit section parsing, duplicate `LC_SYMTAB` rejection, and file-size-limit argument checks, passed all 42 tests on run 47002813227. These checks validate structural consistency only; they do not prove complete Mach-O specification conformance or runtime loadability.

## XB3-E completion

- Python unit tests: 42 tests passed on GitHub Actions run `47002813227`.
- LLVM cross-check: run `47002813122` completed successfully. The job log confirms that XcodeBridge parsed the Apple Clang-generated thin ARM64 object, LLVM inspection succeeded, and all currently supported comparison fields matched.
- Evidence artifact: [Mach-O LLVM cross-check](https://github.com/shton13275-2/XcodeBridge/actions/runs/47002813122).
- Scope: this confirms the supported fields for one compiler-generated thin ARM64 fixture only. It is not full Mach-O conformance, universal-binary slice parity, runtime loading, or Xcode compatibility.

## Next steps

1. Begin XB4 compatibility-layer research, starting with Foundation/CoreFoundation, Objective-C runtime, CoreGraphics, and AppKit.
2. Build a documented API and ABI compatibility matrix before selecting any implementation to integrate.
3. Keep dyld loading, relocations, chained fixups, and code execution out of the static-analysis stage.

1. Expand comparison tests for additional Mach-O variants and edge cases beyond the current thin ARM64 fixture.
2. Extend XB3-D validation to cover additional FAT layouts, duplicate slices, and larger dependency graphs.
3. Add representative real-world Mach-O samples only when their provenance and redistribution terms are clear.
4. Keep dyld loading, relocations, chained fixups, and code execution out of this static-analysis stage.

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

These results establish that the synthetic unit-test suite passed in GitHub-hosted Ubuntu with Python 3.11. They do not establish Windows runtime behavior or compatibility with real Apple-produced Mach-O binaries.

- LLVM comparison correction commit `fb81870`: Python tests and the macOS LLVM cross-check passed on push and pull-request workflows. The LLVM 23.1.6 run generated and inspected the Apple Clang ARM64 object successfully.
- XB3-D dependency graph enhancements: commit `b48e1d61590e81676306c0da5d8d0d4748243b09` passed Python run `47000614600`; the suite ran 31 tests, including architecture mismatch, duplicate exact install-name ambiguity, FAT per-slice matching, and resolved dependency-cycle detection. Documentation-updated head `107a64b6ae3acb77470fa1b7c6b0e2f709076dcb` also passed Python run `47000662380` with 31 tests. Its macOS LLVM cross-check run `47000662542` was queued at the time of this update.

- XB3-C automatic comparison and XB3-D initial implementation, commit `74aabba27a3035eced261b25537f57c0f0ec3b38`: Python test runs `46995526512` (push) and `46995535694` (pull request) completed successfully; each ran 27 tests. macOS LLVM cross-check runs `46995526558` (push) and `46995535687` (pull request) completed successfully. The cross-check report returned `matched` for the supported metadata fields of the Apple Clang-generated thin ARM64 fixture. The job logs confirmed successful parser execution, LLVM inspection, comparison, and report artifact upload.

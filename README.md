# XcodeBridge

Research project exploring the feasibility of running genuine macOS development tools on Windows through compatibility layers.

> **Current status:** Research prototype. This project does not run Xcode or execute macOS binaries.

## Current stage

- XB1: Darling architecture research — documented in the project history.
- XB2: Windows / WSL2 feasibility research — documented in the project history.
- XB3-A/B: Read-only Mach-O metadata parser with section and symbol-table inspection.
- XB3-C: Parser boundary hardening and LLVM comparison tooling. The comparison helper normalizes and compares supported fields instead of relying only on successful tool exit codes.
- XB3-D: Static dependency inventory for explicitly supplied Mach-O files, with architecture-aware resolution, ambiguity reporting, FAT slice matching, and cycle detection.
- XB3-E: Adversarial parser validation. The expanded Python suite passed all 42 tests, and the thin ARM64 LLVM metadata comparison matched on repeated CI runs, including the latest baseline (Python run 47003902598; LLVM run 47003902592).
- XB4: Compatibility-layer research and source-level API probes. The GNUstep Foundation, CoreBase, and Objective-C runtime probes all compiled, linked, and ran successfully on Windows x64 (run 47004828291: `FOUNDATION_PROBE_OK`, `OBJC_RUNTIME_PROBE_OK`, `COREFOUNDATION_PROBE_OK`). The separate Windows Swift Foundation job installs the official Swift 6.4.3 Windows toolchain from a directly downloaded installer after verifying its pinned SHA-256, then discovers the Swift Windows SDK and configures `SDKROOT`. The latest CI run exposed a workflow error: `swiftc -print-target-info` reports one optional runtime directory that is absent from the installation, and the workflow previously stopped instead of filtering it. The workflow now keeps only existing compiler-reported runtime directories; this fix is awaiting CI validation. No Swift Foundation runtime success is claimed. See [XB4 Compatibility Landscape](docs/architecture/xb4-compatibility-landscape.md) and [XB4 API Probe Plan](docs/architecture/xb4-api-probe-plan.md).

## Mach-O parser (XB3-A/B/C)

The parser uses Python 3.11+ and the standard library. It inspects thin 32-bit/64-bit Mach-O files and FAT binaries. It reports headers, load commands, segment and section metadata, symbol-table entries, dylib dependencies, rpaths, and selected build-version data.

It is deliberately read-only: it does not load code into memory, execute binaries, resolve dependencies at runtime, apply relocations, or implement dyld. XB3-C validates section ranges against their containing segment and rejects overlapping FAT slices.

### Run tests

```powershell
$env:PYTHONPATH = "src"
python -m unittest discover -s tests -v
```

On Linux / WSL2:

```bash
PYTHONPATH=src python -m unittest discover -s tests -v
```

### Inspect a file

```bash
PYTHONPATH=src python -m xcodebridge.macho /path/to/sample
```

The command prints JSON metadata. It does not execute the input file.

### Compare against LLVM

```powershell
$env:PYTHONPATH = "src"
python scripts/compare_macho_llvm.py .\path\to\sample.dylib --output .\comparison-report.json
```

The helper records the input SHA-256, XcodeBridge metadata, LLVM version and raw output, then compares normalized header, section, symbol, segment, and build-version fields when available. Each field is marked `matched`, `mismatch`, or `unsupported`. The overall result is `matched`, `mismatch`, `partial`, or `not-run`.

Automatic field comparison currently supports thin Mach-O files. FAT files are still parsed, but automatic LLVM field parity is not claimed for them. A partial result is not proof of full parser parity.

### Static dependency inventory (XB3-D)

Pass the exact files to inspect; the tool does not scan directories or follow paths embedded in binaries:

```powershell
$env:PYTHONPATH = "src"
python -m xcodebridge.dependencies .\App .\Frameworks\Example.framework\Example --output .\dependencies.json
```

Linux / WSL2:

```bash
PYTHONPATH=src python -m xcodebridge.dependencies ./App ./libExample.dylib --output ./dependencies.json
```

The report lists each image slice, its `LC_ID_DYLIB` install name, rpaths, and load dependencies. It resolves only exact install-name matches among the explicitly supplied files with matching CPU type/subtype. A unique basename match for an `@rpath` dependency is labeled candidate-only because dyld's ordered rpath search is not implemented. System paths are classified but never opened.

This is a static inventory, not a dyld implementation and not proof that a binary can load or run.

## XB4 Windows API probes

The Windows workflow is `.github/workflows/xb4-windows-api-probes.yml`. It contains separate GNUstep Objective-C and Swift Foundation jobs. Source probes live under `tests/xb4/`.

The workflow currently pins GNUstep MSVC toolchain release `release-20250219` and Swift 6.4.3. The probes are source/API smoke tests, not Apple ABI tests. Their results will be recorded in [XB4 API Probe Plan](docs/architecture/xb4-api-probe-plan.md) only after CI logs confirm build, link, and runtime outcomes.

## Documentation

- [Mach-O Parser Design](docs/architecture/macho-parser.md)
- [XB4 Compatibility Landscape](docs/architecture/xb4-compatibility-landscape.md)
- [XB4 API Probe Plan](docs/architecture/xb4-api-probe-plan.md)

## Development principles

1. Document each new feature and architectural decision.
2. Keep parsing separate from loading and execution.
3. Treat all binary input as untrusted and validate bounds.
4. Add automated tests for each parser behavior and malformed-input case.
5. Do not claim Xcode compatibility until it is demonstrated by reproducible tests.
6. Respect applicable Apple software licensing and platform requirements.

# XcodeBridge

Research project exploring the feasibility of running genuine macOS development tools on Windows through compatibility layers.

> **Current status:** Research prototype. This project does not run Xcode or execute macOS binaries.

## Current stage

- XB1: Darling architecture research — documented in the project history.
- XB2: Windows / WSL2 feasibility research — documented in the project history.
- XB3-A/B: Read-only Mach-O metadata parser with section and symbol-table inspection — implemented; XB3-B CI passed.
- XB3-C: Added section-within-segment and non-overlapping FAT-slice validation plus malformed-input tests — GitHub Actions CI passed (push run 46989946566; PR run 46989950935).

## Mach-O parser (XB3-A/B/C)

The parser uses Python 3.11+ and the standard library. It inspects thin 32-bit/64-bit Mach-O files and FAT binaries. It reports headers, load commands, segment and section metadata, symbol-table entries, dylib dependencies, rpaths, and selected build-version data.

It is deliberately read-only: it does not load code into memory, execute binaries, resolve dependencies, apply relocations, or implement dyld. XB3-C adds checks that file-backed sections stay inside their parent segment's file range and that FAT slices do not overlap. XB3-C's GitHub Actions push and pull-request test runs both passed.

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

A comparison helper captures XcodeBridge and LLVM `llvm-readobj` results for the same Mach-O file:

```powershell
$env:PYTHONPATH = "src"
python scripts/compare_macho_llvm.py .\path\to\sample.dylib --output .\comparison-report.json
```

The report records the input SHA-256, parser JSON, LLVM version, command, and raw output. It requires manual review; it does not automatically certify parser parity. A macOS GitHub Actions workflow builds an ARM64 Mach-O object with Apple Clang, runs the comparison, and uploads the evidence report. The first attempt exposed an unsupported LLVM 23.1.6 command-line option; the helper has been corrected and the workflow is being rerun. See the [Mach-O Parser Design](docs/architecture/macho-parser.md) for details.

## Documentation

- [Mach-O Parser Design](docs/architecture/macho-parser.md)

## Development principles

1. Document each new feature and architectural decision.
2. Keep parsing separate from loading and execution.
3. Treat all binary input as untrusted and validate bounds.
4. Add automated tests for each parser behavior and malformed-input case.
5. Do not claim Xcode compatibility until it is demonstrated by reproducible tests.
6. Respect applicable Apple software licensing and platform requirements.

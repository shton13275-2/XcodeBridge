# XB9-30: Xcode Mach-O inventory command

## Goal

Make the file-backed reader usable against a caller-supplied real macOS binary
and broaden dependency extraction to the dylib command families commonly
emitted by Apple toolchains.

## Changes

- Recognize LC_LOAD_DYLIB, LC_ID_DYLIB, LC_LOAD_WEAK_DYLIB,
  LC_REEXPORT_DYLIB, LC_LAZY_LOAD_DYLIB, and LC_LOAD_UPWARD_DYLIB.
- Preserve the raw command identity, install name, timestamp, current version,
  and compatibility version.
- Add scripts/macho_inspect.c, a read-only command-line tool that accepts one
  Mach-O path and emits a JSON inventory containing the selected x86_64 slice,
  dylib commands, image identity versus dependency roles, and LC_RPATH entries.
- On Windows the CLI accepts native wide command-line paths and converts them
  strictly to UTF-8 before calling the file reader.
- JSON output escapes control and non-ASCII bytes so output remains valid JSON
  independent of the console code page.

## Usage

Build with the XB9-29 reader and metadata sources, then run from PowerShell:

    .\macho_inspect.exe "D:\MountedMacOS\Applications\Xcode.app\Contents\MacOS\Xcode"

Redirect stdout to preserve the JSON report:

    .\macho_inspect.exe "D:\path\to\Xcode" > xcode-macho-inventory.json

The tool is intentionally read-only. It does not map, load, bind, or execute
the inspected file. It currently selects x86_64 only, has fixed metadata
capacities, and reports one image rather than recursively traversing an app
bundle.

## Validation boundary

Windows CI creates thin and FAT Mach-O fixture files on disk, compiles the
reader and CLI with MSVC /W4 /WX, runs the parser probe, invokes the CLI,
and parses its JSON output. This proves the report path on disk-backed test
fixtures. It does not claim that an Apple-distributed Xcode executable has
already been inspected: a genuine Xcode Mach-O sample must be supplied from a
legitimate local installation for that final validation.

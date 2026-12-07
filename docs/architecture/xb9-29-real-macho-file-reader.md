# XB9-29: Read real Mach-O files and select universal x86_64 slices

## Goal

Open an actual host filesystem file, read its bytes with a hard size bound,
validate its container, select the x86_64 image, and feed that image to the
existing load-command metadata parsers.

## Implementation

- Uses CreateFileW and ReadFile on Windows after strict UTF-8 path conversion.
  A portable stdio path permits local non-Windows test execution.
- Rejects non-disk Windows handles, negative sizes, files above 512 MiB,
  failed reads, and invalid arguments.
- Supports thin 64-bit x86_64 Mach-O and big-endian FAT/FAT64 universal files.
- Bounds the architecture table to 64 entries, validates each slice range and
  alignment exponent, rejects duplicate x86_64 slices, and selects exactly one.
- Runs the existing dylib-command and LC_RPATH parsers against the selected
  slice. It never maps the file as executable code.
- Stages parsed records and commits outputs only after both parsers and output
  capacity checks succeed.
- Preserves LC_ID_DYLIB and LC_LOAD_DYLIB command values for later inventory
  separation.

## Validation

The probe writes thin and universal Mach-O fixtures to disk and invokes the
production reader on those paths. It checks install-name and runpath parsing,
the selected universal slice offset and size, capacity failure, and missing
file handling. This is a real filesystem read, but the fixtures are synthetic,
not Apple's proprietary Xcode binaries.

The Windows workflow compiles with MSVC /W4 /WX /std:c11 and executes the probe.

## Scope boundary

This does not claim an actual Xcode executable has been inspected yet. It
provides the file-backed reader and universal-slice selection needed for that
next validation. Recursive dependency opening, @rpath/@loader_path expansion,
symlink resolution, image mapping, dyld binding, Objective-C class resolution,
and initializers remain out of scope. Only x86_64 is currently parsed.

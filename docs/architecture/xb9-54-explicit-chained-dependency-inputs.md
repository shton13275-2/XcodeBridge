# XB9-54: Explicit dependency-image inputs for chained-fixup analysis

## Scope

XB9-54 extends the file-based chained-fixup analyzer with an explicit mapping
from a dylib install name referenced by the root image to a caller-supplied
Mach-O file path.

The API accepts one root Mach-O path and zero or more dependency mappings.
For example, the install name @rpath/libExample.dylib may be mapped to an
explicit /path/to/libExample.dylib input.

Only those supplied files are opened. The analyzer does not search standard
library locations, expand @rpath, follow @loader_path, inspect arbitrary
filesystem candidates, or download missing dependencies.

## Architecture selection

Each dependency file is parsed once. For each root architecture slice, the
analyzer selects a dependency only when exactly one dependency slice has the
same CPU type and CPU subtype. Missing, unreadable, mismatched, duplicate, and
unreferenced inputs remain separately visible in the report.

The install-name key must exactly match a dylib path from the root image's load
commands. A different alias is not used as a substitute.

## Analysis behavior

Selected dependency images are passed to the existing chained-import symbol
resolver. The resolver can then match an imported symbol against explicitly
available export metadata, including its provider image and export record.
The existing bind-addend calculator and site-mapping validator remain
independent stages.

## CLI

The file analyzer accepts repeatable explicit dependency arguments:

    python -m xcodebridge.chained_file_analysis main.macho --dependency "@rpath/libExample.dylib=/path/to/libExample.dylib"

## Validation

Synthetic fixtures include a root ARM64 image with one chained bind entry and
one load-command dependency, plus an ARM64 dylib exporting the requested
symbol. A second dependency fixture has a different CPU architecture.

Tests cover successful export-metadata resolution, the unresolved case when no
dependency is supplied, architecture mismatch, an unreadable dependency, an
install-name mismatch, argument validation, and the execution boundary.

This stage resolves static symbol/export metadata only. It does not calculate
a live process address, load an image, apply a fixup, authenticate a pointer,
modify memory, or execute Mach-O code. It does not establish a complete dyld
implementation or validate a real Xcode.app installation.

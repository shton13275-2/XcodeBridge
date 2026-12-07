# XB9-54: Explicit dependency-image inputs for chained-fixup analysis

## Scope

XB9-54 extends the file-based chained-fixup analyzer with explicit mappings
from dylib install names in the reachable dependency graph to caller-supplied
Mach-O file paths.

The API accepts one root Mach-O path and zero or more dependency mappings.
For example, the install name @rpath/libExample.dylib may be mapped to an
explicit /path/to/libExample.dylib input.

Only those supplied files are opened. The analyzer does not search standard
library locations, expand @rpath, follow @loader_path, inspect arbitrary
filesystem candidates, or download missing dependencies.

## Architecture selection

Each dependency file is parsed once. Starting with the root image's dylib
load commands, the analyzer follows exact install-name strings from each
selected dependency image's own dylib load commands. This bounded traversal
supports multi-level dependencies and re-export chains while detecting cycles
through a visited-name set.

For each root architecture slice, a dependency is selected only when exactly
one dependency slice has the same CPU type and CPU subtype. Missing, unreadable,
mismatched, duplicate, and unreferenced inputs remain separately visible in
the report. An install-name key must exactly match a load-command name in the
reachable graph; a different alias is not used as a substitute. No path
expansion or filesystem search is performed.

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

Tests cover successful direct export-metadata resolution, a two-library
re-export chain, the unresolved case when a direct or transitive dependency is
not supplied, architecture mismatch, an unreadable dependency, an install-name
mismatch, argument validation, and the execution boundary.

This stage resolves static symbol/export metadata only. It does not calculate
a live process address, load an image, apply a fixup, authenticate a pointer,
modify memory, or execute Mach-O code. It does not establish a complete dyld
implementation or validate a real Xcode.app installation.

# XB6-2: Bundle-wide static Mach-O dependency analysis

## Goal

Connect XB6-1's bounded filesystem inventory to the existing Mach-O parser and static dependency analyzer. This produces one report for an explicitly supplied Xcode-style bundle.

## Operation

Run:

    PYTHONPATH=src python -m xcodebridge.bundle_analysis /path/to/Xcode.app --output xcode-bundle-analysis.json

The command inventories the bundle, selects files identified as Mach-O by magic, rechecks candidate paths, applies file-count and file-size limits, and reuses the existing parser and dependency graph analyzer. The JSON combines filesystem entries, architecture slices, install names, dependency edges, parse errors, and cycle observations.

Default limits are 250,000 filesystem entries, depth 64, 50,000 Mach-O files, and 512 MiB per file. A report is partial when a scan limit is reached, a candidate is skipped, or a discovered Mach-O file fails parsing.

## Resolution semantics

Only exact install-name matches among supplied images with matching CPU type and subtype are confirmed. @rpath basename matches remain candidate-only because ordered run-path expansion is not implemented. Unmatched dependencies remain unresolved. System paths are classified by prefix only and are not checked on disk.

## Safety

No embedded dependency path is opened. No symlink is followed. No library is loaded and no executable code is run. This is static metadata analysis, not a dyld implementation.

## Validation

Synthetic tests cover a bundle containing an executable and framework-style dynamic library, exact install-name edge creation, file-size limits, Mach-O count limits, and invalid options. These tests do not replace a scan of an actual Xcode.app installation.

## Evidence boundary

A complete report means the bounded traversal and selected-file analysis completed without recorded skips or parse errors. It does not mean all dependencies are resolved, that the bundle is complete, or that Xcode can run on Windows. A real Xcode.app scan is still required.

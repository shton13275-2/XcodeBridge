# XB6-5: Consolidated static-analysis evidence and readiness assessment

## Goal

Provide a single, machine-readable assessment of what the bounded bundle scan actually established and what remains unverified.

## Evidence assessment fields

The combined report includes:
- filesystem inventory completeness;
- Mach-O coverage: no Mach-O files, all discovered files parsed, or partial/failed;
- parse error count;
- dependency-resolution counts by category;
- whether all non-system dependency edges have exact install-name and architecture matches;
- count of system dependencies that remain unverified;
- explicit false values for Xcode runtime compatibility and Xcode launch establishment;
- next evidence required before a controlled XB7 experiment.

The assessment does not convert static analysis into a runtime compatibility verdict. A complete filesystem scan can still contain unresolved or context-dependent dependencies.

## XB6 completion criteria

XB6 provides a bounded inventory, static parsing of discovered Mach-O images, architecture-aware dependency graph evidence, bundle containment relationships, dyld token classification, and an explicit evidence assessment. The implementation is validated using synthetic fixtures and CI.

A scan of an actual Xcode.app remains a separate required evidence step. No actual Xcode installation has been supplied to this project, so the actual Xcode dependency graph is not yet known.

## XB7 handoff

Before an Xcode launch experiment, retain a real bundle report and review its skipped files, parse failures, unresolved edges, architecture mismatches, ambiguous candidates, and external system dependencies. Treat process creation, loader success, framework initialization, and usable GUI startup as distinct milestones.

Even a complete static report does not establish that Xcode can run on Windows.

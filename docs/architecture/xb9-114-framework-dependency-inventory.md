# XB9-114: Framework dependency inventory

## Goal

Correlate the existing read-only Xcode-style bundle inventory and Mach-O
dependency graph with framework bundle directories. The result makes local
framework relationships and external Apple framework references visible
without claiming that those frameworks are compatible or executable.

## Implementation

The bundle analysis now emits a framework_dependency_inventory object
alongside the existing bundle and Mach-O reports. It contains:

- one record for every discovered .framework directory;
- Mach-O image paths and architecture slices contained by each framework;
- incoming references from other images and outgoing references from images
  contained by the framework;
- dependency references grouped by framework name, including local,
  unresolved local, system public, system private, and other external
  framework scopes; and
- separate resolution status copied from the existing dependency analyzer.

A framework name is extracted only from an explicit .framework path
component or from the known containing framework of a resolved target.
The implementation does not infer a canonical executable from a framework
directory name.

## Validation

Synthetic on-disk Mach-O fixtures verify:

- an app executable referencing a local framework by exact install name;
- a framework image referencing the system Foundation framework;
- architecture/image containment reporting;
- an unresolved @rpath reference to a known local framework remaining
  unresolved rather than being promoted to a successful match; and
- the existing bundle-analysis behavior remains covered by the Python test
  suite.

## Evidence boundary

This is a static correlation layer over files explicitly found by the
existing bundle analyzer. It does not interpret Info.plist,
CFBundleIdentifier, CFBundleExecutable, framework version symlinks, or
canonical framework layout. It does not verify system framework availability
against an Apple SDK, resolve every dyld search path, load code, or execute
initializers.

The CI fixtures are synthetic. No actual Xcode.app or Apple framework binary
has been scanned as part of this milestone. A complete inventory report is
not evidence of API/ABI compatibility, successful framework initialization,
or Xcode launch on Windows.

# XB9-55: Bundle-backed chained-fixup analysis

## Goal

Connect the bounded Xcode-style bundle inventory and its architecture-aware
static dependency graph to the file-based chained-fixup analyzer. The caller
must explicitly select each root Mach-O image; the implementation does not
guess a bundle's canonical executable from its name or location.

## Invocation

The Python API accepts one or more bundle-relative paths (or absolute paths
already inside the bundle):

    analyze_bundle(
        "Xcode.app",
        chained_roots=["Contents/Developer/Applications/Tool.app/Contents/MacOS/Tool"],
    )

The CLI exposes the same opt-in behavior:

    python -m xcodebridge.bundle_analysis Xcode.app --chained-root "Contents/Developer/Applications/Tool.app/Contents/MacOS/Tool"

The ordinary bundle inventory and dependency report remain available when no
chained roots are requested.

## Dependency mapping

For each selected root, the integration walks only graph edges confirmed by
the existing static bundle dependency analyzer:
- exact install-name matches;
- confirmed loader-relative path matches; and
- confirmed runpath matches from the supported ordered runpath expansion.

The integration maps the exact load-command dependency string to the selected
target file and passes that map to the XB9-54 file-based chained-fixup analyzer.
The traversal is bounded to already selected bundle images and tracks visited
image IDs to avoid dependency cycles.

A name is mapped only when every reachable occurrence is resolved and points
to the same file. If the same install name resolves to multiple files, or any
reachable occurrence remains unresolved/context-dependent, that name is not
passed to chained analysis. These cases remain visible as graph gaps or
mapping conflicts rather than being silently guessed.

Root paths must resolve to discovered, selected, non-symlink Mach-O files
inside the scanned bundle. The number of roots is bounded by
max_chained_roots (default 128). The existing file-size and bundle inventory
limits continue to apply.

## Validation

Synthetic bundle fixtures place a chained-bind image and an export-provider
dylib inside a bundle. The successful case verifies that the bundle graph
supplies the correct explicit dependency file and the chained import resolves
to export metadata. Negative cases verify that a missing graph edge remains
unresolved and that outside-bundle, non-Mach-O, and duplicate roots are
rejected.

This is static metadata integration only. It does not load images, calculate
runtime addresses, apply fixups, authenticate pointers, modify memory, execute
Mach-O code, or validate an authentic Xcode.app installation. A complete
report does not establish dyld, Objective-C, Swift, AppKit, or Xcode runtime
compatibility.

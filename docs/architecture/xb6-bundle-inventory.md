# XB6-1: Xcode-style bundle filesystem inventory

## Goal

Create a bounded, read-only inventory of an explicitly supplied application bundle directory. The first implementation establishes a reliable filesystem inventory before attempting to parse every Mach-O dependency in a full Xcode installation.

## Inventory fields

For each entry, the report records its relative path, classification, and path-role tags. Regular files also record their byte size. Directory bundles are recognized by suffix, including .app, .framework, .xpc, .appex, .bundle, .plugin, .kext, .dSYM, .xcframework, and .xctest.

Regular files are classified using a four-byte magic check for supported Mach-O/FAT signatures and a small extension map for common framework resources, property lists, Swift module metadata, static archives, and linker maps. Mach-O files are only identified, not parsed, in XB6-1.

## Safety and limits

- The scanner requires an explicit directory path.
- It does not follow symbolic links.
- It reads at most four bytes from each regular file for format identification.
- It does not open dependency paths, load libraries, or execute binaries.
- Default bounds are 250,000 filesystem entries and 64 directory levels.
- Reaching either bound or encountering traversal errors marks the report as partial.
- A partial report must not be interpreted as a complete inventory.

Run it with:

    PYTHONPATH=src python -m xcodebridge.bundle_inventory /path/to/Xcode.app --output xcode-bundle-inventory.json

## Validation

Unit tests use a synthetic bundle tree containing framework and XPC bundle directories, a Mach-O magic fixture, and a property list. They also verify symlink non-traversal, entry-limit reporting, and invalid inputs.

## Evidence boundaries

No Xcode.app installation was scanned as part of this implementation. The tests validate the scanner against synthetic fixtures only. This stage does not parse Mach-O load commands, resolve dyld paths, identify every Apple service mechanism, or establish Xcode runtime compatibility on Windows.

# XB9-31: Recursive Xcode bundle Mach-O scan

## Goal

Enumerate Mach-O candidates beneath a caller-supplied Xcode.app directory on Windows and produce a JSON inventory. This is a read-only discovery stage; it does not load or execute Apple binaries.

## Behavior and limits

- Recursively walks ordinary directories and files using Win32 wide-character APIs.
- Skips reparse points (including junctions and symbolic links) to avoid cycles and traversal outside the selected bundle.
- Checks file magic before invoking the XB9-29 disk-backed reader; non-Mach-O files are ignored.
- Reports each candidate's path, x86_64 slice metadata, dependency install names, and runpaths, or a per-file inspection status.
- Limits traversal to depth 64, 200,000 regular files, and 20,000 Mach-O candidates.
- Scope remains x86_64; other architectures are not inventoried yet.

## Validation boundary

Windows CI uses a synthetic directory tree containing thin and FAT Mach-O fixtures plus ordinary text files. This verifies traversal and aggregation against controlled fixtures only. It does not establish compatibility with a genuine Apple Xcode.app; that requires testing against a legitimately obtained local Xcode installation.

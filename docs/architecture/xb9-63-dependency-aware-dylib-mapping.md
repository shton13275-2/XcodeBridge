# XB9-63: Dependency-aware MH_DYLIB mapping transaction

## Goal

Connect XB9-62's recursively discovered file closure to the bounded Windows
MH_DYLIB mapper and the existing dependency-ordered map/bind/rollback
transaction.

## Mapper allowlist expansion

The mapper now accepts and validates:
- sectionless, bounded LC_SEGMENT_64 records;
- exactly one LC_ID_DYLIB;
- LC_LOAD_DYLIB, weak-load, re-export, lazy-load, and upward-load
  dependency declarations; and
- LC_RPATH strings.

This is a metadata-only allowlist expansion. It does not add a binder:
LC_DYLD_INFO, bind/rebase streams, chained fixups, exports, symbol tables,
initializers, and all unknown commands remain rejected. The adapter's bind
callback remains a checked no-op only because accepted images cannot carry
those unhandled operations.

## Slice ownership and preflight

The file reader exposes an architecture-selecting slice API that returns
caller-owned bytes with an explicit release function. The mapping bridge:
1. excludes discovery image 0, the root executable, because this mapper only
   accepts MH_DYLIB;
2. requires x86_64 for the current Windows mapper;
3. reads each dependency's selected slice into bounded caller-owned storage;
4. compares its ID, dependency command sequence, runpaths, and selected slice
   size with the discovery snapshot;
5. prepares a strict mapping plan for every dependency before mapping begins;
6. remaps the discovered dependency edges into the dylib-only index space; and
7. runs the existing transaction so dependencies map before dependents.

The total retained slice bytes are capped at 256 MiB and each mapped dylib is
subject to the mapper's 64 MiB file-size and 64 MiB VM-span limits. File bytes
are released after the transaction has copied the segments into Windows
reservations. Mapping handles remain in the output result; a failed rollback
retains unreleased handles so the caller can retry cleanup.

A metadata mismatch or unsupported mapper command fails before the transaction
starts, so no earlier dependency can be left mapped by a later preflight
failure.

## Windows fixture coverage

The MSVC /W4 /WX integration probe writes an executable plus two
segment-bearing dylib files to disk, performs recursive dependency discovery,
and maps the non-root dependency closure through the transaction. It verifies:
- @executable_path expansion to the framework directory;
- a transitive @loader_path dependency;
- exact on-disk metadata agreement before mapping;
- dependency-first mapping and BOUND lifecycle results;
- copied segment bytes at their expected guest VM addresses;
- metadata-change rejection before mapping; and
- chained-fixup command rejection before mapping.

The mapper-specific probe also checks that dependency declarations and
LC_RPATH can coexist with the currently supported segment subset.

These are synthetic on-disk Mach-O fixtures. They are not authentic Apple
framework binaries and do not establish compatibility with real Xcode
frameworks.

## Explicit boundary

The root executable is not mapped by this MH_DYLIB transaction; it remains
the responsibility of the executable loader. This stage maps only the
discovered non-root images that fit the strict no-fixup mapper allowlist.
It does not resolve import symbols, apply classic or chained fixups, register
TLS/unwind state, run initializers, initialize Objective-C or Swift runtimes,
load AppKit, or start Xcode.

This is a dependency-aware mapping transaction for a narrow synthetic subset,
not general dyld or Xcode-on-Windows support.

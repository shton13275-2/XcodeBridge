# XB9-62: Recursive Mach-O dependency file discovery

## Goal

Connect the existing Mach-O load-command reader, dyld path candidate planner,
Windows namespace translator, and host file probe into one bounded dependency
closure discovery pass starting from one explicit root file.

## Root and path namespaces

The caller supplies:
- the root image's absolute POSIX path as dyld should see it;
- the root image's UTF-8 host path, which is opened directly;
- an optional POSIX executable path for @executable_path expansion;
- one or more POSIX-to-Windows path prefix mappings; and
- optionally, a host file-probe callback.

The root host path is explicit because the root executable may be outside a
mounted macOS filesystem namespace. Every discovered dependency candidate is
expanded using the loader image's ordered LC_RPATH values, @loader_path, and
the executable path. The resulting absolute POSIX candidate is normalized
before namespace translation. Dot segments are collapsed, but a path that
would escape the POSIX root is rejected before the host filesystem is probed.

Candidates are checked sequentially in dyld search order. An unmapped candidate
is skipped so a later candidate may still be usable. A host probe error stops
resolution; it is not treated as a missing file.

## Bounded dependency closure

The inventory grows in-place as newly found files are parsed. Newly discovered
images are subsequently scanned, so transitive dependencies are included.
The closure is capped at 32 images and 256 dependency edges. A host path already
present in the closure is reused instead of reading the same mapped file again.

Each dependency record retains its load-command kind and resolved image index.
Required load, re-export, and upward-load dependencies must resolve. A missing
LC_LOAD_WEAK_DYLIB is retained as an optional-missing record. LC_LAZY_LOAD_DYLIB
is retained as deferred and is not traversed in this eager pass.

Every discovered non-root file must contain exactly one LC_ID_DYLIB. A root
executable without LC_ID_DYLIB receives a unique synthetic graph identity.
The existing dependency graph planner then verifies duplicate identities,
cycles, and dependency-first order.

The caller's result is staged and replaced only after the entire closure and
graph have validated. Diagnostics retain the failing image/dependency indices
and the lower-level path, namespace, file-reader, resolver, or graph status.

## Windows fixture coverage

The MSVC /W4 /WX integration probe writes a synthetic executable plus two
synthetic dylib command tables to disk. It verifies:
- root LC_RPATH expansion through @executable_path/../Frameworks;
- a transitive @loader_path dependency;
- path normalization before Windows namespace translation;
- deduplication when a transitive dependency points to an already found file;
- missing weak dependency and deferred lazy dependency recording;
- dependency-first order for the three-image closure;
- failure for a missing required dependency without modifying prior output;
- cycle detection without modifying prior output; and
- traversal rejection before a host file probe can escape the mapped root.

These are synthetic on-disk load-command fixtures, not genuine Apple
framework binaries. The tests verify discovery and metadata integration only.

## Explicit boundary

This stage discovers and inventories files; it does not map them into guest
memory or connect the discovered records to the XB9-60 mapping transaction.
The current bounded MH_DYLIB mapper still rejects dependency-bearing images,
fixup commands, exports, symbols, and initializers. Symbol resolution, classic
or chained fixup application, page-protection integration for real framework
images, Objective-C/Swift runtime initialization, AppKit, and Xcode startup
remain unimplemented.

This stage therefore does not establish general dyld compatibility or prove
that an authentic Xcode.app loads or runs on Windows.

# XB16 entry dependency trace

Run scripts/xb16_xcode_inventory.py on macOS and pass its JSON to
scripts/xb16_compare_xcode.py with --darling-root and --output.
The entry_trace object reports visited bundle images, one shortest discovered
strong chain per missing runtime path (missing_chains), and unresolved chains.
The search follows load, re-export and upward edges. Weak and lazy edges remain
in the global inventory only. Local run paths precede inherited ones. Bundle
paths and resolved framework binary paths both match. Each image is expanded
once with its first discovered context to bound cycles.

This is a partial static estimate. Unscanned images, unknown aliases, unavailable
x86_64 slices and unmatched run paths can leave chains unresolved. Runtime files
are terminal nodes. Presence does not verify symbols or launch, and a missing
path does not establish a launch failure.

Test with python -m unittest discover -s tests -p test_xb16_entry_trace.py

Manual run 52719142051 succeeded: Xcode 26.6 (17F113), 297 x86_64 images, zero inspection errors; 192 present paths, 274 loader-context paths, 36 missing paths, 25 with strong loads. No direct strong missing path was reported. The entry trace visited only one image and had zero unresolved edges; this does not establish complete reachability. Added entry command diagnostics to investigate this limitation. New CI pending.

Inventory now recursively searches the three bundled framework directories for framework executables and dylibs, without scanning Developer SDKs. Paths resolving outside the bundle are excluded. This broadens static coverage but does not inspect all plugins or runtime-loaded images. Run 52719627926 was cancelled; expanded coverage and entry diagnostics require a fresh CI run.

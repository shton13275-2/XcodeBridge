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


## Entry symbol evidence

The macOS inventory now captures undefined x86_64 main-executable symbols
using `nm -m -u`. The Linux comparison matches the reported provider label
against the entry load-command paths; ambiguous or unknown labels stay
unmapped. For each unique existing provider, the in-tree Mach-O parser
inspects the x86_64 dylib's export trie and external symbol definitions once.
The report separates direct exports, re-exports, external definitions,
unobserved symbols, and inspection failures; weak imports remain marked.
Unparsed nm lines and unavailable source metadata remain explicit.
Neither a re-export nor an external definition proves dyld resolution, and
unobserved symbols are not confirmed runtime failures (transitive
re-exports, loader behavior and runtime-generated symbols are not followed).
No binaries or SDKs are transferred. This is main-executable metadata only,
not plugin coverage, ABI compatibility, or proof of Xcode startup.

Run 52724719066 succeeded with 377 x86_64 images, zero inventory errors and 32 parsed entry imports. Provider inspection failed for 19 imports; 13 were not observed in their direct provider. Neither result proves missing runtime symbols. CI now prints each symbol, provider, classification and inspection error to identify the next concrete fix.

Manual run 52727769021 succeeded; 19 imports failed provider inspection with `export trie contains an empty child edge` across AppKit, Foundation, CoreFoundation and libobjc. The remaining 13 were unobserved in libSystem. Strict parsing is preserved; on ValueError the comparison now attempts independent x86_64 LLVM nm external defined-symbol inspection. This fallback is symbol-table evidence only, not export-trie or runtime resolution evidence. CI installs LLVM. New CI and fallback behavior remain unverified; libSystem re-export traversal remains open.

Run 52730250360 succeeded: LLVM fallback observed all 19 previously failed external definitions; 13 libSystem imports remain unobserved. The comparison now follows absolute LC_REEXPORT_DYLIB paths under the runtime root using LLVM private headers, bounded to 128 visited paths, and records downstream definition evidence separately. Relative paths, renamed reexports and actual dyld binding remain unverified. New code has not yet been tested.

Run 52730862269 succeeded but still reported 19 external definitions and 13 unobserved libSystem imports. The traversal now requests LLVM all-headers and prints discovered reexports, bounded header excerpts when none are found, and inspection errors. This is diagnostic, not proof of a fix. New CI remains unverified.

Run 52731507543 succeeded but LLVM header text yielded no reexport matches. Replace text scraping with the existing structured Mach-O parser's LC_REEXPORT_DYLIB path fields. The parser already successfully inspected libSystem itself in the comparison. Downstream parse failures are logged; new traversal is unverified.

Run 52732018474 failed in comparison with KeyError 'path' on LC_REEXPORT_DYLIB. The parser recognized the masked command name but tested the raw command against DYLIB_COMMANDS, omitting path metadata for required-dyld commands. Use base_cmd for dylib dispatch and identity exclusion. New CI remains unverified.

Manual run 52737646481 (#27) succeeded on commit 0a0d9b0: all 32 entry imports have static evidence (19 external definitions, 13 reexport-chain definitions, zero unparsed). libSystem exposes 36 reexport dependency paths. Automatic run #26 failed; newer manual success supersedes it for this inventory. Python and Windows API passed, LLVM cross-check and Darling workflow failed on the same commit; their causes remain to be inspected. Next milestone is runtime symbol resolution and actual application launch, not additional static entry coverage. No runtime success is implied.

## XB16-5: runtime entry-symbol probe

The inventory comparison job now builds an independent SDK-free x86_64
Mach-O with clang and ld64.lld. Each mapped provider is opened with
`dlopen(RTLD_NOW)` in a separate Darling process; every recorded import is
looked up with `dlsym`, stripping exactly one Mach-O underscore.
The JSON artifact distinguishes resolved, unresolved, provider-open failure,
incomplete execution and untested imports, preserving exit and stderr.
Weak imports are reported separately via their existing metadata; the strict
all-import verdict requires every import, including weak ones, to resolve.
A separate process exercises Objective-C lookup/message dispatch, an
NSAutoreleasePool and NSString equality, and NSApplication sharedApplication
under Xvfb. The static comparison artifact is uploaded before runtime checks.
An unsuccessful runtime check fails the job without erasing static evidence.
These tests exercise symbol lookup, not Xcode's original relocation/binding,
ABI correctness of every symbol, window creation or Xcode execution.
The local reporting tests (2) and GCC syntax-only C check passed; the actual
Mach-O build and Darling execution require CI. Linux CI only in this milestone;
WSL2 execution remains a separate follow-up.

Run the local reporting tests:
`python3 -m unittest discover -s scripts -p xb16_runtime_symbols.py -v`.

Manual run 52742241468 (#30) passed both jobs on 02ec40e: all 32 entry imports resolved at runtime via dlsym (AppKit 3, CoreFoundation 2, Foundation 1, libobjc 13, libSystem 13). The independent initialization check passed. Automatic run #29 was cancelled/skipped; the newer manual run supersedes it. This is Linux Darling with Xvfb, not WSL2 or actual Xcode execution. Next priority is WSL2 replication and local Xcode launch diagnostics; do not interpret symbol lookup as full ABI compatibility.

Added a Windows 2025 WSL2 runtime job to the actual inventory workflow. It reuses the Linux comparison metadata and existing verified Ubuntu 26.04 setup, installs pinned Darling, and runs the same SDK-free probe under a dedicated ordinary user with Xvfb. Results are uploaded separately. The new job has not yet been validated; it does not test WSLg or execute Xcode.

Run 52744614433 (#32): inventory and Linux comparison passed; Windows installed Ubuntu 26.04 and confirmed WSL2 kernel 6.18.58.1. The installer stopped at line 3 with invalid pipefail option due to CRLF checkout. Normalize the installer stream to LF before passing to bash, preserving pipefail in the outer script. WSL2 runtime results remain unverified. Python and LLVM checks passed on e7908ec.

Run 52746841417 (#33) verified all 32 runtime imports on WSL2, all five provider processes exited 0, and Objective-C/Foundation initialization markers appeared. AppKit initialization failed with exit 134 and a Wayland compositor connection error (WAYLAND_DISPLAY=wayland-0). Match the existing Xvfb harness by unsetting Wayland, using an explicit user-owned Xauthority file and running from the dedicated user's home. This correction awaits CI; native WSLg and actual Xcode launch remain unverified.

Manual run 52764929560 (#38) on 29b8148 passed inventory, Linux comparison/runtime and WSL2 runtime. WSL2 resolved 32/32 imports and emitted OBJC_OK, FOUNDATION_OK, APPKIT_OK; initialization_passed=true. Mesa reported a DRI3 acceleration warning, not a gate failure. Earlier failed runs #35–37 are superseded by #38. The next priority is an actual local Xcode launch using app_launch, not additional exhaustive symbol probes. Xcode execution, WSLg and complete ABI compatibility remain unverified.

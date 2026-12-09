# XB9-119: Resolve Objective-C metadata pointers through chained fixups

## Goal

Connect the XB9-118 read-only Objective-C metadata reader to the existing
bounded x86_64 chained-fixup validator and intent collector. The result can
inspect class and method metadata whose pointers are stored as supported
DYLD_CHAINED_PTR_64_OFFSET values, without mutating the source file or mapping
executable memory.

## Implemented

- Parses the Mach-O load-command table to locate LC_SEGMENT_64,
  LC_DYLD_CHAINED_FIXUPS, __TEXT, and dependent dylib command count.
- Validates the existing format-6 chained-fixup subset before using any intent.
- Applies same-image REBASE intents to a private scratch copy as preferred
  guest VM addresses. The immutable source bytes are never changed.
- Preserves superclass BIND intents as unresolved metadata: library ordinal,
  import addend, and symbol name (for example an _OBJC_CLASS_$_... symbol).
- Rejects BIND intents in absolute method pointer fields that are needed by
  the current class/method view. The reader does not pretend to resolve those.
- Commits class/method outputs only after fixup validation, metadata parsing,
  and bind classification all succeed.

## Validation

Windows x64 CI compiles with MSVC /W4 /WX /std:c11. The probe writes a
synthetic Mach-O image to disk, reads it through the production file reader,
then exercises a format-6 chain containing class-list, class-data,
class-ro, method-list, and selector-reference rebases plus an imported
superclass bind. It checks that the class hierarchy and method records are
recovered and that the superclass import remains a symbolic unresolved
reference.

## Boundaries

This is not a full dyld implementation. The existing chained-fixup module
supports only its documented x86_64 DYLD_CHAINED_PTR_64_OFFSET subset:
4 KiB pages, uncompressed symbols, restricted import ordinals, and one chain
start per page. Multi-start pages, arm64e/authenticated pointers, other
pointer formats, weak imports, compressed symbol pools, and special ordinals
remain unsupported. Categories, metaclasses, protocols, class_rw_t,
pointer-authenticated metadata, and runtime registration remain out of scope.

The BIND record for a superclass is recorded, not resolved. The dependency
image must still be independently loaded and its class metadata located
before a runtime can link that superclass. No IMP is invoked, no Apple
runtime is emulated by this pass, and the fixture is synthetic rather than
an Apple-produced Xcode binary.

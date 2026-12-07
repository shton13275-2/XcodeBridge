# XB9-67: Bounded x86_64 chained-fixup preflight

## Goal

Connect the existing chained-fixup metadata work to the Windows MH_DYLIB
validation path without applying chained pointer updates yet. The new C parser
is read-only: it inspects the file-backed pointer chains and rejects any form
outside the deliberately supported subset before the mapper reserves memory.

The mapping plan is version 3 and retains the chained-fixup payload offset and
size. The runtime adapter reparses the file and compares the full plan before
mapping, so a changed payload cannot silently reuse a stale plan.

## Supported input subset

- One LC_DYLD_CHAINED_FIXUPS version-0 payload in a 64-bit x86_64 MH_DYLIB.
- DYLD_CHAINED_PTR_64_OFFSET (pointer format 6) only.
- 4 KiB chain pages, one ordinary chain start per page, and the 4-byte next
  stride used by this pointer format.
- Uncompressed symbol-name pools and chained import record formats 1, 2, and 3.
- Non-weak imports using the self-image ordinal or a positive ordinal within
  the image's declared dependency list.
- Rebase targets that resolve inside a mapped segment of the same image.

## Validation

The mapper requires the chained-fixup payload to be wholly contained in the
unique __LINKEDIT segment. The payload must not overlap the load-command
table, classic rebase or bind streams, export trie, symbol table, or string
table.

The parser bounds the payload size, import count, symbol-name length, segment
count, and total traversed pointer count. It validates header and relative
offsets, starts-in-image and starts-in-segment records, segment offsets relative
to __TEXT, page sizes and page counts, page/file/VM pointer-site bounds,
reserved pointer bits, dependency ordinals, symbol-name termination, and
same-image rebase targets. For this native subset, format-6 rebase words must
have a zero high8 field; other values are reported unsupported rather than
treated as ordinary image-relative offsets. A chain that crosses a page, leaves file-backed
segment bytes, overlaps its previous pointer, or exceeds the page-derived walk
limit is rejected.

The parser reports counts for imports, bind sites, rebase sites, and segments.
These are validation counts only; the native mapper does not interpret them as
resolved symbols or applied fixups. The mapper rejects images that combine this
chained-fixup payload with non-empty classic rebase or bind streams, avoiding an
ambiguous mixed processing order.

The runtime adapter also refuses to promote an image with pending chained
fixups to BOUND. The mapping transaction therefore rolls back such an image
until a later stage provides a dedicated chained-fixup application path.

## Windows fixtures

The new standalone MSVC /W4 /WX probe covers a valid format-6 rebase,
single- and two-word chains using the 4-byte next stride, a valid format-6
bind, all three supported import-record layouts, an unsupported pointer
format/high8 value, an out-of-image rebase target, an out-of-range import
ordinal, and a truncated payload.

The MH_DYLIB mapper fixture also verifies that a valid chained-fixup payload
is retained in mapping-plan version 3, that a tampered plan is rejected before
allocation, and that an unsupported pointer format or invalid rebase target
is rejected during read-only validation.

## Explicit boundary

This stage does not apply chained fixups, resolve chained imports to live
addresses, calculate an ASLR slide, change memory protections, modify mapped
memory, authenticate pointers, run initializers, or execute Mach-O code.
ARM64/ARM64E pointer formats, multi-start pages, compressed symbol pools,
weak imports, special library ordinals, other page sizes, root executables,
TLS/unwind registration, Objective-C/Swift initialization, authentic Apple
Frameworks, AppKit, and Xcode startup remain unsupported.

Fixtures are synthetic Mach-O files. Passing these checks is not evidence that
an authentic Apple framework or Xcode binary can be loaded on Windows. The next
stage must add a separately bounded application/resolution path and test it
before claiming runtime support.

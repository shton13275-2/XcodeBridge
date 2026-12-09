# XB9-122: Canonicalize Objective-C selectors across mapped images

## Goal

Turn selector names recovered from method-list entries into one canonical
selector-ID space across the already mapped application image set. Preserve
the original mapped string addresses as aliases so a later dispatch layer can
normalize pointer-valued SEL inputs without guessing which image owns them.

## Implemented

- The XB9-118 metadata reader now retains the resolved selector-string VM
  address in each parsed method record. For relative method lists, this is
  the final selector-string address after the supported direct/indirect
  selector rule has been applied.
- The XB9-121 registration candidate carries both that guest VM address and
  its mapped host address.
- Candidate validation checks that the selector string range is readable in
  the owning mapped image and that its bytes exactly match the parser result.
- The selector pool interns selectors by exact NUL-terminated byte spelling.
  Equal names from different images share one nonzero ID within that pool.
- Every distinct mapped selector-string address is retained as an alias to
  the canonical ID. Exact repeated address/ID pairs collapse to one alias;
  conflicting aliases are rejected.
- Output entry and alias arrays are staged. Invalid method data, capacity
  exhaustion, conflicting aliases, or overlapping output/count buffers leave
  caller arrays unchanged.

## Validation

Windows x64 CI compiles with MSVC /W4 /WX /std:c11. It re-runs the XB9-121
mapped class/superclass/IMP candidate probe and separately exercises selector
name deduplication across different image addresses, alias-to-ID lookup,
unknown-address rejection, capacity limits, malformed pointers, conflicting
alias records, and overlapping output buffers.

## Boundaries

This interns selectors present in supported Objective-C method lists only.
It does not yet enumerate every objc_selrefs entry, patch selector reference
slots, create a complete guest-object/SEL translation map, rewrite Mach-O
memory, or connect canonical IDs to the XB9-117 dispatch thunk. IDs are
pool-local and assigned by first-seen order; they are not persistent IDs
across launches. The canonical host string pointers remain valid only while
their owning mapped images remain alive.

The implementation does not call Apple runtime registration functions,
invoke IMPs, execute +load, or claim compatibility with an Apple-built Xcode
binary. Tests use controlled synthetic mapped-image fixtures.

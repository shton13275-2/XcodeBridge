# XB9-102: Materialize SysV argument snapshots into a Win64 call frame

## Scope

Bridge the XB9-101 SysV AMD64 signature plan to the Windows x64 positional argument layout. The caller supplies a normalized byte snapshot for each source-level argument, together with its Win64 value category. The materializer builds a stable staging object containing the first four positional integer/XMM register values, the remaining eight-byte stack slots, and copied temporary storage for by-reference values.

## Win64 placement rules in this milestone

- Positions zero through three use the matching positional register number. Scalar binary32/binary64 values use XMM0 through XMM3; integer values use RCX, RDX, R8, and R9.
- Positions four and later use eight-byte stack slots. The stack payload excludes the 32-byte Win64 shadow area, which belongs to the eventual assembly caller.
- Aggregates of 1, 2, 4, or 8 bytes are copied by value into an integer slot. Other aggregates and vectors are copied to aligned temporary storage, and the slot contains a pointer to that storage.
- The value category is explicit because SysV eightbyte classes alone do not distinguish a scalar float from an aggregate with SSE fields.
- A frame owns all indirect temporaries and must remain at a stable address until the target call returns.

## Validation and failure behavior

The routine checks the XB9-101 argument count and register-bank limits, source-plan consistency, each byte snapshot's size/category/alignment, stack-spill count, temporary-storage bounds, and stack-area bounds before writing the output. A reported error leaves the caller's frame unchanged.

The initial limits are 16 arguments, 96 bytes of positional stack arguments, 2048 bytes of indirect temporary storage, and 32-byte temporary alignment. These are explicit bounds, not claims of unlimited ABI coverage.

## Evidence

The Windows x64 probe composes the XB9-98 classifier, XB9-99 argument allocator, XB9-100 stack layout, and XB9-101 signature plan with this materializer. It checks positional GP/XMM selection, by-reference mixed aggregates, stack slots, aligned 256-bit vector temporaries, preservation of the source SysV spill decision, and transactional failure.

## Boundaries

This is not yet a callable generic gateway. It consumes normalized argument byte snapshots; it does not capture live SysV argument registers or incoming stack bytes, reserve a live Windows shadow-space frame, call a target, translate return registers, handle hidden Win64 structure-return arguments, or implement variadic calls. It emits no machine code and does not load or execute Xcode or Apple frameworks.

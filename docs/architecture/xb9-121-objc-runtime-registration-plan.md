# XB9-121: Prepare Objective-C registration candidates from mapped images

## Goal

Connect the XB9-118/119 per-image metadata and XB9-120 cross-image class graph
to the already mapped and bound application image set. This phase determines
whether class objects, superclass pointers, method entries, and IMPs are
actually present at valid addresses in the Windows mappings.

## Implemented

- Accepts one inspected Objective-C metadata view for every discovered image,
  in discovery order, plus the completed root-and-dependency application result.
- Requires the root mapping and every discovered dependency mapping to remain
  owned and BOUND. Dependency image identity and ordered dependency names are
  checked against discovery snapshots and validated mapping plans.
- Builds the XB9-120 cross-image graph and rejects duplicate class names,
  unresolved or ambiguous superclass references, and malformed metadata.
- Translates full class_t ranges only through readable mapped segments.
- Translates method-list entry ranges only through readable mapped segments
  (24-byte absolute entries and 12-byte relative entries).
- Translates IMP addresses only through segments whose initial protection is
  executable.
- Verifies that each mapped class_t.superclass slot already contains the
  mapped host address of its graph-resolved parent; root superclass slots
  must already be null.
- Stages all class and method candidates and copies outputs only after every
  check succeeds. Failures zero the returned counts and preserve caller arrays.

## Validation

Windows x64 CI compiles with MSVC /W4 /WX /std:c11. The probe uses two mapped
images and verifies an imported superclass pointer, class/method candidate
addresses, selector/type metadata, and executable IMP ranges. Negative cases
cover a superclass slot that does not match the graph, unresolved superclass
imports, non-executable IMP ranges, incomplete BOUND dependencies, and
insufficient output capacity with output atomicity.

## Boundaries

This is a read-only registration-preparation plan. It does not call
objc_registerClassPair or any other live runtime entry point, mutate isa or
class_t memory, construct selector/class name intern tables, invoke +load,
or execute IMPs. Metadata views must originate from the XB9-118/119 readers
for the exact immutable file slices retained by the application result.
The test mappings and metadata are synthetic and are not Apple-produced
Xcode binaries.

# XB9-120: Link Objective-C classes across Mach-O images

## Goal

Turn the per-image records from XB9-118 and XB9-119 into a bounded class
graph. This is the metadata integration step between extracting Objective-C
class records and building a live runtime registry.

## Implemented

- Accepts up to 64 views of inspected Mach-O images, each with its install
  name, ordered dependency install names, class records, and method records;
  the graph is bounded to 4,096 class nodes.
- Emits both per-image superclass coordinates and a flattened graph-node
  index for resolved superclass edges.
- Resolves nonzero raw superclass VM addresses only within the owning image.
- Resolves imported superclass symbols by exact dependency ordinal,
  dependency install name, and _OBJC_CLASS_$_ClassName symbol spelling.
- Distinguishes roots, locally resolved parents, imported parents, unresolved
  references, and ambiguous dependency/class matches.
- Validates class-name termination and method-array ranges before graph work.
- Detects inheritance cycles and stages output atomically; capacity, malformed
  input, and cycle failures leave caller nodes unchanged.

## Validation

Windows x64 CI compiles with MSVC /W4 /WX /std:c11. Its synthetic graph
probe covers a class imported from a dependent image, a local superclass,
an unresolved import, duplicate dependency-image ambiguity, insufficient
output capacity, and a two-class inheritance cycle. The final Windows run
`48240865930` completed successfully, including compilation with warnings as
errors and execution of every graph probe.

## Boundaries

This is symbolic class-graph construction only. It does not load dependency
images, apply additional fixups, inspect categories or metaclasses, allocate
Objective-C objects, construct isa state, register classes with a live
runtime, or invoke method IMPs. Dependency identity uses exact install-name
matching; no basename or filesystem-path guessing is performed. A class
reference not present in the supplied image set remains unresolved.

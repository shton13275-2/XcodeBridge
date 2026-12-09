# XB9-118: Read Objective-C class and method metadata from Mach-O

## Goal

Extend the real file-backed Mach-O reader with a bounded, read-only inspection
pass for Objective-C class metadata. This is the first bridge from bytes read
from a Mach-O file to the synthetic dispatch registry introduced by XB9-117,
without treating guest addresses as host pointers or executing code.

## Implemented

- Accepts thin x86_64, little-endian MH_EXECUTE, MH_DYLIB, and MH_BUNDLE slices
  returned by xb_macho_read_file_slice_for_arch.
- Validates LC_SEGMENT_64 commands, segment file/VM extents, section ranges,
  load-command bounds, and fixed resource limits before following metadata.
- Locates __objc_classlist sections and reads class-list entries only through
  validated file offsets.
- Reads class_t fields needed for superclass and data lookup, masks
  FAST_DATA_MASK, then reads static class_ro_t name and base method-list fields.
- Extracts class names, superclass guest VM addresses, selector names, method
  type encodings, and implementation guest VM addresses.
- Supports absolute 64-bit method entries and relative method entries with
  direct or indirect selector references.
- Stages all results and commits them only after the complete image succeeds.
  Capacity errors, malformed extents, and unsupported pointer encodings fail
  closed with zero output counts and unchanged caller arrays.

## Deliberate boundaries

This is metadata inspection only. It does not map image segments, apply rebase
or chained-fixup operations, resolve external classes, invoke IMPs, register
live Objective-C classes, or make an Apple runtime claim. The reader rejects
method-list arrays and does not yet traverse categories, metaclasses,
protocols, ivars, properties, class_rw_t, or pointer-authenticated metadata.
IMP values remain guest VM addresses, never host function pointers. A future
registration layer must wait for validated guest-to-host translations after
the image mapping and fixup stages.

The metadata pass requires class and metadata pointers to be ordinary preferred
VM addresses in file-backed segments. Chained or otherwise encoded pointers
return unsupported_format; the parser does not guess an encoding.

## Validation

Windows x64 CI compiles with MSVC /W4 /WX /std:c11. The probe writes a
synthetic Mach-O file to disk, reads its x86_64 slice through the production
file reader, and inspects a classlist with a base class and subclass, each with
one method. It checks names, inheritance addresses, selectors, type
encodings, IMP VM addresses, output atomicity on capacity failure, and
rejection of an invalid class pointer.

The fixture is synthetic, not an Apple-produced Xcode executable. This result
does not establish compatibility with Xcode and does not connect metadata to
executable dispatch.

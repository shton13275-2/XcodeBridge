# XB9-81: Route exact Mach-O imports through typed bridge entries

## Goal

XB9-80 added a small, signature-specific conversion helper for a Darwin
ext80 value crossing to a Windows binary64 callback. That helper is not a
callable import trampoline and does not, by itself, change the addresses
written into Mach-O bind slots.

This stage adds the missing *selection and routing contract*: an application
may provide a bounded registry that maps exact imported symbol names to
guest-ABI callable bridge entry points. Root classic pointer binds and root
format-6 chained binds both consult the same registry after resolving the
actual provider export.

## Registry contract

Each entry declares:

- The exact, case-sensitive Mach-O symbol name.
- A supported signature identifier (currently one unary double-to-double
  signature).
- The guest ABI (SysV AMD64) and host ABI (Microsoft x64).
- The address of a callable bridge entry that uses the guest ABI.

The entry's bridge address must already be a real function-call thunk with
the declared signature. A buffer conversion routine such as
`xb9_bridge_ext80_unary_to_win64` is not itself a substitute for such a
callable thunk. The registry deliberately does not manufacture executable
code, infer C prototypes from Mach-O metadata, or pretend that a helper with
a different C signature is callable through an imported function pointer.

## Routing behavior

`xb_macho_map_discovered_application_with_import_bridges` accepts an
optional caller-owned registry. Both root bind paths apply it only after
the exact dependency ordinal and exported symbol have been resolved.

- An exact registry match substitutes the registered guest-ABI bridge
  address before the bind addend is applied.
- An unregistered symbol keeps the original resolved provider address.
- A NULL registry preserves the original API and direct-binding behavior.
- Duplicate symbols, invalid addresses, unsupported ABI pairs, unsupported
  signatures, and oversized registries are rejected before mapping begins.
- The registry is read-only and caller-owned; no entries or bridge code are
  retained by the application result.

The previous `xb_macho_map_discovered_application` API remains available
and delegates to the new path with a NULL registry.

## Validation

The platform-independent registry probe checks exact matching, case
sensitivity, legacy pass-through, duplicate rejection, ABI/signature
allowlists, null bridge addresses, capacity limits, and unchanged output
values on failure.

The Windows root application fixture then verifies that one registered
symbol routes both its classic bind and chained bind to the bridge address.
The chained pointer addend is applied after bridge selection. The existing
unregistered fixture continues to verify direct provider-address binding.
A duplicate registry is rejected before the root image or dependencies are
mapped, leaving the caller's result unchanged.

## Explicit boundary

This is import-address routing, not an automatic ABI thunk generator.
The registry is trusted integration metadata: Mach-O bind records do not
contain C function prototypes, and the current validator only accepts the
declared unary double signature. A bridge author must supply a correctly
typed SysV entry that safely invokes the Windows target. The XB9-80 ext80
conversion helper remains a separate primitive until a true callable
guest-signature thunk is implemented and tested.

The Windows root application fixture is synthetic. No authentic Xcode
executable, Apple system framework, Apple Objective-C runtime, or AppKit
binary is loaded or executed. This stage does not establish Xcode-on-Windows
compatibility.

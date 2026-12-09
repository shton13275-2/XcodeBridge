# XB9-125: Read guest objc_super descriptors through a checked memory reader

## Goal

Remove the host-pointer assumption from the real `objc_msgSendSuper2` dispatch path. Read the public two-pointer descriptor from guest virtual memory through an explicit checked callback, then resolve its `current_class` address against class VM addresses retained from XB9-121 metadata candidates.

## Implemented

- Extend the immutable dispatch class record with its preferred guest `class_t` VM address. The registry builder copies this address from each XB9-121 class candidate and rejects zero or duplicate addresses.
- Add `xb9_objc_guest_memory_read_fn`. The callback receives a guest virtual address, destination buffer, and byte count; it must copy the entire requested range or fail. A guest pointer is never converted into a directly dereferenceable host pointer on this path.
- Add `xb9_objc_runtime_registry_build_with_guest_memory_reader`. The existing builder remains as a compatibility wrapper for synthetic XB9-117 tests. The callback and its context must outlive all dispatch thunks that use the registry; callbacks must be thread-safe and reentrant because dispatch can be concurrent or recursive.
- For super2 sends with a configured reader, require an aligned, nonzero descriptor address whose full two-pointer range does not overflow the 64-bit address space. Copy the descriptor through the callback, preserve its guest receiver, and resolve its `current_class` by exact match against either the registered preferred guest VM address or the rebased host mapping address. The latter is important because the existing Mach-O rebase path writes mapped host pointers into relocated pointer slots.
- Pass the translated host-side class record to the existing superclass lookup. The assembly gateway still restores the original guest receiver into RDI and canonical selector into RSI before tail-transferring to the selected IMP.
- Fail closed for unreadable/misaligned descriptors, unknown guest Class addresses, and nil receivers. No `isa` bits or private object layout are read.
- Preserve the legacy host-readable super descriptor only when no guest reader is installed and every registered class has a zero guest-class address. This remains the XB9-117 synthetic-fixture compatibility path; a metadata-backed registry without a reader fails closed.

## Validation

The Windows 2025 registry/dispatch workflow compiles with Clang `-Wall -Wextra -Werror`, runs the XB9-124 ordinary/super2 and selector-normalization probes, and adds focused checks for:

- A guest descriptor at a synthetic virtual address is read through the callback and resolves `current_class` by rebased host address and by preferred guest VM address.
- An unreadable guest descriptor is rejected without dereferencing that numeric address as a host pointer.
- Unknown class addresses and nil receivers fail closed without entering an IMP.
- A missing reader cannot activate the host-pointer fallback for metadata-backed classes; that compatibility path is limited to addressless XB9-117 synthetic classes.
- Zero, duplicate, unaligned, or cross-domain colliding guest/mapped class addresses are rejected while registry output remains unpublished.
- A metadata-backed registry created without a guest-memory reader rejects super2 before treating the descriptor address as host memory.
- The inherited XB9-117 host-readable synthetic `objc_super` regression remains intact.

## Boundaries

This is a checked translation interface, not yet a complete guest virtual-memory subsystem. A production caller still needs to supply a reader that can safely read the guest memory region containing the `objc_super` descriptor, including stack memory where applicable. The current Mach-O image mapper alone does not establish stack mapping.

Ordinary receiver-to-class lookup still uses the explicit guest-object mapping table from XB9-117; this step does not inspect or infer `isa`, tagged-pointer, or non-pointer-isa layouts. The stage does not mutate class metadata, register classes with Apple's runtime, invoke `+load`, or demonstrate an Apple-built Xcode binary.
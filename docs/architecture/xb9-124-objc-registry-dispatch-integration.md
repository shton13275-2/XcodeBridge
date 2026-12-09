# XB9-124: Connect mapped Objective-C candidates to dispatch

## Goal

Build a stable, immutable XB9-117 dispatch registry from the read-only class and method candidates produced by XB9-121 and the canonical selector pool produced by XB9-122/123. This is the first data-path integration between parsed Mach-O metadata and the synthetic SysV dispatch gateway.

## Implemented

- `objc_runtime_registry` copies class names, class/method records, selector entries, and selector aliases into owner-managed storage. Its ordinary and `objc_msgSendSuper2` bindings point into that stable owner.
- The builder validates flattened superclass indexes, superclass host-address agreement, class/method ranges, unique class/object identities, selector names, and method-to-alias membership. Candidate ownership is checked before publication; failures leave the caller's owner object unchanged.
- Selector aliases are sorted by mapped address. The dispatch registry requires this ordering and uses bounded binary lookup to map an incoming SEL address to its pool-local selector ID.
- The SysV gateway restores the canonical selector string address into RSI before tail-transferring to the selected IMP. The original receiver, other GP/vector arguments, stack arguments, and RAX/AL state remain preserved.
- The gateway's RAX save is moved before temporary-register setup so the original value is no longer overwritten before preservation.
- A Windows x64 probe builds the selector pool from method candidates plus a `__objc_selrefs` candidate, constructs a two-class hierarchy, exercises an ordinary override and super2 fallback, and verifies alias normalization reaches the IMP with the canonical SEL pointer.

## Validation

The dedicated Windows 2025 workflow compiles the adapter, selector pool, dispatch resolver, W^X thunk manager, assembly gateway, and integration probe with Clang warnings-as-errors. The executable checks canonical selector forwarding, ordinary/super2 lookup, nil/unknown fail-closed behavior, and failure atomicity.

## Boundaries

This remains a controlled bridge fixture, not live Apple Objective-C runtime registration. Guest objects are still mapped through an explicit object-to-class table; this stage does not decode actual `isa` layouts or translate guest `objc_super` records. It does not patch `class_t`, method lists, `__objc_selrefs`, or image memory, does not call `objc_registerClassPair` or `+load`, and does not claim compatibility with an Apple-built Xcode binary. Class and selector metadata must outlive every thunk using the owner; destroy those thunks before destroying the owner. The IMP's exact call-site signature remains a caller/ABI contract.

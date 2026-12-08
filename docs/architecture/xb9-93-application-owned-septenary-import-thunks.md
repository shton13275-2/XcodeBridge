# XB9-93: Application-owned seven-argument import thunks

## Goal

Connect the fixed seven-`uintptr_t` SysV-to-Win64 thunk introduced in XB9-92 to the Mach-O import bridge registry and heterogeneous application mapping API.

## Registry and callback binding

The import bridge signature enum now includes `POINTER_SEPTENARY`. The registry validates it as an explicit SysV AMD64 guest to Windows x64 host signature. The application callback union has a typed seven-argument callback member; the heterogeneous mapping API rejects a NULL member before thunk allocation, creates the typed per-symbol thunk, and records the generated entry point under the exact imported symbol.

The application-owned thunk descriptor remains the common page descriptor plus the signature ID. Thus normal cleanup and release-pending handling are reused rather than creating a second ownership path.

## Import coverage

The synthetic root -> Provider -> Core fixture imports `_root_symbol` at three sites:

- root classic bind;
- root chained bind with its +3 pointer addend; and
- Provider classic bind.

The heterogeneous binding for `_root_symbol` is now the seven-pointer-argument callback. The other four signature kinds (pointer unary, ext80 unary, pointer binary and pointer quad) remain in the same heterogeneous callback list as separate owned entries.

The probe verifies all three import sites point to the same owned seven-argument thunk (with the chained addend preserved), then calls that entry via a Win64 wrapper which performs a SysV guest call with six register arguments and the seventh stack argument. It checks the callback result and call count, all five page protections, NULL callback rejection, and that every thunk page is released only after root and dependency images have been unmapped.

## Boundaries

This adds one exact fixed seven-pointer-sized signature to the registry; it does not infer prototypes from Mach-O metadata. It does not add arbitrary argument-count marshalling, variadic handling, floating-point or aggregate classification, or cross-ABI exception/unwind translation. The XcodeBridge loader remains a bounded experimental loader using synthetic fixtures; no genuine Xcode executable or Apple runtime is loaded or executed.

# XB9-106: Own descriptor-driven SysV entry thunks in the Mach-O runtime

## Scope

Connect the XB9-105 per-symbol SysV-to-Win64 thunk manager to the existing Mach-O import-bridge registry and application result. Callers provide an explicit immutable `xb9_sysv_amd64_entry_binding` for each imported function because Mach-O bind records do not contain C function prototypes.

The new application API creates one generic thunk per binding, registers its guest entry address, and passes the same registry through root classic binds, root chained binds, and dependency-image binds. The application result owns the generated executable pages and releases them only after all mapped images have been successfully unmapped.

## Ownership contract

The application result owns each generated entry thunk. The binding descriptor and the classification, argument-plan, stack-placement, signature-plan, and value-kind arrays referenced by it remain caller-owned. They must remain immutable and valid until `xb_macho_release_discovered_application` succeeds.

The existing bounded eight-level TLS nesting limit and the XB9-105 destruction rule remain in force. Owners must prevent new guest calls before release begins; the current manager does not wait for active calls.

## Validation

The Windows runtime-application probe builds a one-argument pointer signature through the real classifier and signature planner, maps the fixture dependency graph, and verifies that the generated generic entry is written into root classic, root chained, and provider import slots. It invokes the entry from a SysV register context, checks the Win64 callback result, verifies PAGE_EXECUTE_READ protection, and confirms that the code page is freed only after all images are unmapped.

## Boundaries

This milestone wires generic descriptor-driven thunks into the current fixture-based Mach-O import path. It does not claim to load or execute Xcode, dyld, Objective-C runtime, or Apple frameworks. AVX/YMM capture, x87 returns, hidden structure returns, variadic functions, cross-ABI exception propagation, automatic prototype discovery, and quiescent active-call destruction remain unsupported.

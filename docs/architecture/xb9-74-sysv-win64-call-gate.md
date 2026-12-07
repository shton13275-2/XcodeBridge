# XB9-74: Exercise the SysV AMD64 to Windows x64 call boundary

## Goal

Turn XB9-73's compiler-codegen observation into a controlled executable
boundary test. Windows x64 is the host ABI. The small guest entry is explicitly
compiled with the SysV AMD64 calling convention, and its callback is explicitly
typed as a Windows x64 function pointer.

The fixture tests both directions in one call chain:

1. A Windows-hosted main function calls a SysV-ABI guest entry through a
   function pointer.
2. The SysV guest entry calls an eight-argument Windows-ABI host callback.
3. The host callback reads stack-backed arguments and returns a known 64-bit
   result to the guest, which returns it to the Windows host.

The eight integer arguments deliberately exceed both ABIs' register argument
counts. This exercises register arguments and stack arguments on both sides
of the transition.

## Implementation

The probe uses Clang's explicit function ABI attributes:

- sysv_abi marks the guest entry and its function-pointer type.
- ms_abi marks the host callback and its function-pointer type.

The test does not contain a hand-written assembly trampoline. Clang emits the
register/stack conversion for calls between the differently attributed
function-pointer types. This is a proof of the compiler-supported boundary
that a later runtime wrapper can build upon; it is not yet wired into the
Mach-O loader or imported-symbol resolver.

The callback computes a weighted sum from eight distinct arguments. The
expected result is 454. The host executable prints the success marker only
when the host-to-guest entry and guest-to-host callback both preserve the
arguments and return value.

## Validation

A local Clang 17.0.0 Linux-host experiment passed the same mixed-ABI function
call and returned 454. Windows CI compiles the test for
x86_64-pc-windows-msvc, runs the resulting Windows executable on a
Windows 2025 runner, and uploads the generated assembly as evidence.

The Windows run is the authoritative host-side check for this stage.

## Explicit limits

This fixture covers integer/pointer-sized arguments, eight-argument stack
passing, and a 64-bit integer return. It does not yet validate floating-point
or vector arguments, aggregate/structure returns, variadic functions,
exceptions/unwinding across the boundary, callbacks retained after the call,
thread-local state, or Darwin process-entry stack semantics.

The call gate is not integrated with real Mach-O imports. No authentic Xcode
binary is loaded or executed. Before integration, each bridged symbol family
needs an explicit ABI contract and focused tests.

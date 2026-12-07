# XB9-75: Extend the SysV and Windows x64 call boundary to FP and aggregates

## Goal

Extend XB9-74's successful integer-only cross-ABI fixture to cover two major
classes that a production guest/host bridge must handle: floating-point
arguments/returns and aggregate values.

The test is deliberately separate from the integer-only probe. It uses
explicit SysV AMD64 and Microsoft x64 function types and keeps the callbacks
out of line so the compiler must emit the ABI transition.

## Coverage

### Mixed integer and floating-point arguments

Both guest-entry/callback pairs take ten alternating integer and double
arguments. This causes the two calling conventions to allocate general-purpose
and XMM registers differently and requires additional arguments to be passed
on the stack.

One Windows callback returns a double. The SysV guest returns that value to
the Windows caller. The expected result is exactly 205.0.

### Aggregate argument and return

The test uses a 16-byte C structure containing two 64-bit integers.

The Windows host calls a SysV guest function that returns this structure. The
SysV guest then calls a Windows callback with the same structure as a by-value
argument, and the Windows callback returns a new structure.

The two ABIs classify this 16-byte aggregate differently: the tested SysV
function returns its two integer eightbytes in RAX/RDX, while the Windows x64
callback uses caller-provided result storage and receives the by-value
aggregate indirectly. The compiler-generated call sequence must translate
both directions.

The callback calculates the expected pair {105, 570} from the seed and the
mixed arguments. The probe fails if either field changes.

## Implementation

- sysv_abi marks the guest entry and its function pointer.
- ms_abi marks Windows callbacks and their function pointers.
- noinline keeps actual cross-ABI calls in the optimized executable.
- A Windows executable is compiled for x86_64-pc-windows-msvc.

CI also emits an unoptimized assembly listing and uploads it alongside the
executable and captured execution marker. The optimized executable is run on
the Windows 2025 runner.

## Validation boundary

A local Clang 17.0.0 Linux-host execution passed the same mixed-ABI source and
returned the expected aggregate and double values. A Windows-target assembly
generation pass also succeeded locally. Windows CI is the authoritative
execution test for the Microsoft x64 host ABI.

This stage covers integer and floating-point scalars, ten alternating
arguments, stack argument passing, a double return, and a two-word aggregate
passed and returned across both ABI boundaries.

It does not yet cover vector types, long double, variadic functions, C++
non-trivial objects, exceptions/unwinding across the boundary, callbacks
retained after the call, TLS, or Darwin process-entry stack semantics.

## Explicit limits

This remains a compiler-generated ABI fixture; it is not a handwritten
production thunk and is not integrated with the Mach-O loader or imported
symbol resolver. No authentic Xcode binary is loaded or executed. Each real
imported symbol family will need a documented ABI contract before bridging.

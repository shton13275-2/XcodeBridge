# XB9-108: Validate stack arguments through generic SysV import thunks

## Scope

Add an end-to-end Windows runtime-application test for a seven-integer-argument function routed through the XB9-106 descriptor-driven application import API.

## Coverage

The test constructs all seven pointer-sized integer argument descriptors using the real SysV classifier and signature planner. It asserts that the seventh SysV argument is assigned to the incoming stack, and that exactly one stack placement exists for argument index six.

The generated generic entry thunk captures the six SysV GP argument registers plus the seventh value from the guest stack. The existing Win64 call-frame materializer and dispatcher then place the target's arguments into the positional Win64 registers and outgoing stack area. The Windows test wrapper calls the entry using the real SysV register/stack contract and checks the callback result and invocation count.

As in XB9-106/107, the test verifies that root classic, root chained, and provider dependency imports share the same thunk, and that application release frees its code page after images are unmapped.

## Boundaries

This is fixture-based Windows runtime validation. It does not execute Xcode or Apple frameworks. The XB9-105 TLS nesting, caller-owned descriptor lifetime, no-active-call-quiescence, aggregate-return, AVX/YMM, x87, variadic and exception-boundary limitations remain unchanged.

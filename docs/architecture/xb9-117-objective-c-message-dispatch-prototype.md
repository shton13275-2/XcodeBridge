# XB9-117: Objective-C message dispatch prototype

## Goal

Turn the XB9-116 message-dispatch contract into a bounded executable
x86_64 Darwin SysV guest to Windows x64 host prototype. The implementation
uses a synthetic immutable class/method registry and does not parse Apple's
private runtime metadata.

## Components

- \`objc_dispatch.h/.c\`: immutable class, method and guest-object mapping
  records; registry validation; ordinary lookup; and \`objc_msgSendSuper2\`
  lookup starting at \`current_class->superclass\`.
- \`objc_dispatch_entry.S\`: dedicated SysV entry gateway. It snapshots RAX
  (including AL), RDI/RSI/RDX/RCX/R8/R9, and the low 128 bits of XMM0-XMM7.
  It calls a Win64 resolver, restores the original argument registers and
  stack pointer, and tail-jumps to the selected SysV IMP. The caller's return
  address and stack-argument bytes remain at their original locations.
- \`objc_dispatch_thunk_manager.c\`: emits a 23-byte per-binding entry stub,
  places the immutable binding in R10, and uses VirtualAlloc/VirtualProtect
  to publish the stub as execute-read (W^X).
- \`objc_dispatch_probe.c\`: exercises override and inherited lookup, super2
  lookup, a nil receiver, missing receiver/method fail-closed behavior,
  recursive dispatch, concurrent use of one immutable thunk, mixed GP/XMM
  arguments, a stack argument, and executable-page protection.

## ABI behavior covered by the fixture

The probe calls a synthetic IMP with receiver and selector in RDI/RSI,
additional integer arguments in the SysV GP bank, floating arguments in XMM0
and XMM1, and an integer stack argument. The IMP returns directly to the
original caller because the gateway uses a tail transfer rather than a C
wrapper around the IMP.

The Win64 resolver receives only the immutable binding, original receiver
(or a host-readable synthetic super descriptor), selector, a status pointer,
and an output slot for the actual guest receiver. For super2 sends it resolves
from current_class->superclass but returns super_record->receiver; the gateway
restores that actual receiver in RDI before tail-transferring to the IMP. It
does not consume or rebuild the method's remaining arguments.
No per-call global or TLS scratch is used by the gateway; each invocation owns
its save area on the native stack.

## Validation and explicit limits

The new Windows Actions workflow compiles all C with
\`-Wall -Wextra -Werror\`, links the assembly gateway, runs the probe, and
checks evidence markers. A passing workflow validates this synthetic gateway
and registry only; it is not evidence that Apple's Objective-C runtime,
Apple-built Mach-O metadata, Foundation, AppKit, or Xcode has been executed.

Current boundaries:

- Registry records are caller-owned and immutable while a thunk is live.
- The guest-object-to-class table is an explicit synthetic map; actual object
  layout, non-pointer isa decoding and image metadata registration are absent.
- The super descriptor supplied to the helper must be host-readable. A
  guest-memory translation/read interface is needed before real Mach-O use.
- The initial nil/error path returns scalar zero. Aggregate hidden-result,
  stret/fpret variants and signature-specific zeroing remain unimplemented.
- XMM0-XMM7 low 128-bit state is preserved. AVX/YMM upper lanes, AVX-512,
  x87/vector special cases and general exception propagation are not covered.
- Forwarding, dynamic method resolution, class methods, cache invalidation,
  categories, \`+load\`/\`+initialize\`, ARC/weak references, Blocks and runtime
  metadata registration are outside this prototype.
- The prototype is x86_64-only and does not claim Apple binary compatibility.

## Promotion gates

- O2 ordinary dispatch: synthetic override/inherited lookup and tail-dispatch
  tests pass on Windows x64.
- O3 super dispatch: synthetic super2 lookup begins at the superclass and
  tail-dispatches to that IMP.
- Nil behavior: scalar nil return path returns zero without dereferencing a
  receiver. Other return classes remain blocked.
- Concurrency/reentrancy: one immutable thunk is exercised concurrently and
  recursively without shared mutable invocation state.
- Next: add signature-aware nil return handling and guest-memory translation
  for super descriptors, then begin metadata registration from a pinned
  Mach-O fixture.

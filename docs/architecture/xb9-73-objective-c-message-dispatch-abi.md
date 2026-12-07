# XB9-73: Compare Apple and Windows Objective-C message-dispatch code generation

## Goal

Measure an important ABI boundary that remains after the bounded x86_64 Mach-O
loader work: Apple-compiled Objective-C code and a Windows-hosted GNUstep
runtime do not necessarily use the same call convention or message-send entry
points, even when both target x86_64.

This stage compiles the same minimal Objective-C source into assembly for
three configurations. It does not link, load, or execute Apple code and does
not require Apple SDK headers or libraries.

## Method

The source declares a small root class and a child class with two methods:
one sends a message to an ordinary receiver, and one sends a message to super.
The test source includes no headers. The verifier passes -nostdinc and stores
all generated assembly and a machine-readable JSON summary as CI evidence.

| Variant | Target / Objective-C runtime | Ordinary send | Super send |
|---|---|---|---|
| Apple Darwin | x86_64-apple-macosx10.15 / macosx-10.15 | objc_msgSend | objc_msgSendSuper2 |
| Windows GNUstep default | x86_64-pc-windows-msvc / gnustep-2.0 | objc_msgSend | objc_msg_lookup_super, then indirect IMP call |
| Windows GNUstep lookup-sender mode | x86_64-pc-windows-msvc / gnustep-2.0 | objc_msg_lookup_sender, then indirect IMP call | objc_msg_lookup_super, then indirect IMP call |

The lookup-sender variant changes only Clang's dispatch code-generation mode
through -Xclang -fobjc-dispatch-method=legacy. The selected Objective-C runtime
remains gnustep-2.0; this does not select the GCC Objective-C runtime ABI.

## Key observation: the platform calling convention changes the argument registers

The generated Apple x86_64 methods pass the receiver and selector in RDI and
RSI. The Windows x64 methods pass them in RCX and RDX. In the lookup-sender
variant, the sender context is additionally passed in R8.

This is expected from the two target ABIs, but it has a direct consequence for
XcodeBridge: the fact that an Apple Mach-O image and a Windows runtime both
use x86_64 does not make a direct call between their functions ABI-safe.
A Windows implementation of an Objective-C entry point compiled with the
Microsoft x64 convention cannot simply be called as though it had the Darwin
System V convention. A future compatibility layer needs explicit guest-to-host
call gates for imported runtime and operating-system functions, and the gate
must preserve the semantics of the specific function being bridged.

The super-send entry point is a second mismatch. Apple code generation calls
objc_msgSendSuper2, whereas the tested Windows GNUstep default code generation
uses objc_msg_lookup_super and then calls the returned IMP. Supporting the
ordinary objc_msgSend name alone would therefore not be sufficient.

GNUstep's own runtime API documentation describes objc_msg_lookup_sender as
the new ABI's lookup function and notes that its message.h exposes objc_msgSend
on selected architectures. Clang's selected dispatch mode determines which
code shape is emitted; the verifier records the actual output rather than
inferring it from the runtime name alone.

## Validation

The Windows workflow compiles three variants using the Clang installed with
the Windows runner:

- Apple Darwin x86_64 target, using the compiler's macOS Objective-C runtime
  selection and no Apple SDK.
- Windows x64 with the GNUstep 2.0 runtime and compiler-default dispatch.
- Windows x64 with the GNUstep 2.0 runtime and the lookup-sender dispatch
  override.

The verifier checks method-local assembly for the expected runtime entry
points and argument registers. It writes the full assembly files and
objc-message-dispatch-abi-report.json to the workflow artifact.

This establishes compiler-codegen differences for the tested Clang build. It
does not establish Apple runtime behavior, runtime metadata compatibility,
ARC/weak-reference equivalence, framework compatibility, or Xcode launch.

## Next engineering boundary

The next technically necessary layer is an explicit SysV AMD64 guest-to-Windows
x64 host call gate. It must translate argument registers, stack arguments,
shadow space, stack alignment, preserved registers, return values, and any
function-specific structure-return convention. Objective-C dispatch is one
consumer of that gate; the same boundary applies to imported C functions and
Darwin process entry. This follow-up should start with a tiny controlled
assembly fixture before any real framework or Xcode binary is allowed to call
through it.

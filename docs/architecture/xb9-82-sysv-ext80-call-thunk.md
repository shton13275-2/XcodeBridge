# XB9-82: A real SysV ext80 function-call thunk

## Goal

XB9-80 provided a conversion/callback helper and XB9-81 allowed an import
registry to select a guest-ABI entry point. Neither alone demonstrated a
call made using Darwin's actual x86_64 `long double(long double)` calling
convention.

This stage adds one deliberately symbol-specific x86_64 assembly thunk.
It accepts the Darwin/SysV ext80 function signature and invokes one explicitly
linked Windows x64 `double(double)` callback through the XB9-80 conversion
helper.

## ABI contract

For the supported SysV AMD64 guest signature:

- The 80-bit extended argument occupies a 16-byte stack slot. Its ten
  meaningful bytes use the little-endian ext80 representation.
- The return value is delivered in x87 `ST(0)`.
- The thunk reads the argument from the incoming stack slot, converts it to
  binary64, and delegates to the Windows callback adapter.
- On success, the thunk loads the converted ext80 result into `ST(0)`.
- On invalid ext80 input, the thunk does not call the Windows callback and
  returns a canonical x87 quiet NaN in `ST(0)`.

The adapter call itself follows SysV AMD64. The callback pointer has the
Microsoft x64 ABI type, so the compiler-generated callback invocation uses
the Windows register, stack, and return conventions.

Both assembly entries carry Windows x64 SEH unwind annotations for their
fixed prologues. This describes stack/register restoration for Windows
unwinding; it does not translate language exceptions or unwind state across
the guest/host ABI boundary.

## Scope

The assembly entry is intentionally fixed to the linked
`xb9_windows_double_callback` symbol. This proves one real
`long double(long double)` guest call through one `double(double)` Windows
callback. It is not a generic callback generator, does not allocate executable
code, and does not support multiple independently configured targets through
one entry point. Additional imported functions require their own signature-
correct thunks or a later, separately validated per-target thunk manager.

The Windows-target compiler's native `long double` remains binary64. The
guest ext80 stack argument and x87 return are handled explicitly in assembly;
the C helper only receives byte buffers and never assumes the host compiler's
`long double` representation.

## Validation

The Windows 2025 workflow now compiles the assembly with the converter,
callback adapter, registry, and a dedicated probe. The probe uses a SysV
assembly caller to place the 16-byte ext80 argument slot and to capture/pop
the x87 return value.

It verifies:

- An exact 1.25 ext80 input reaches the Windows callback and returns 2.75.
- A halfway input narrows to binary64 using ties-to-even and returns 2.25.
- A malformed ext80 input does not invoke the callback and returns the
  documented quiet-NaN sentinel.
- The import registry accepts the new long-double-to-binary64 signature and
  selects the address of this actual assembly thunk.

The existing buffer-level XB9-80 tests remain in the workflow.

## Explicit boundary

This is a real call-convention bridge for one fixed callback target, not
general ABI compatibility. It covers one scalar ext80 argument and one
binary64 result. Other signatures, vectors, aggregates, variadic functions,
exceptions/unwind semantics, callbacks with per-symbol dynamic targets,
Objective-C runtime integration, and authentic Apple frameworks remain out
of scope.

All executable fixtures are synthetic. No authentic Xcode binary or Apple
runtime is loaded or executed, and this stage does not establish
Xcode-on-Windows compatibility.

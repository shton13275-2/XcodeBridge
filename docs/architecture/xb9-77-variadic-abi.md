# XB9-77: Define the variadic boundary between SysV and Windows x64

## Goal

Extend the fixed-signature call-gate work to variadic calls, where the two
ABIs have additional rules for floating-point register arguments and va_list.

## Supported direction: SysV guest to Windows variadic host callback

The Windows test callback is a native Microsoft x64 variadic function. It
uses va_start and va_arg to consume five double arguments and return their
sum. A SysV guest function calls it through a Microsoft-ABI variadic function
pointer.

On Microsoft x64, floating-point variadic arguments in register positions
must also be duplicated into the corresponding general-purpose argument
registers. Remaining arguments are passed in the caller's stack argument area.
The Windows callback's va_arg loop verifies that the duplicated register
values and the stack-passed values are all readable and correctly ordered.

## Supported direction: Windows host to SysV variadic entry

A second fixture calls a SysV variadic function pointer from the Windows host.
The small SysV entry checks the fixed count in RDI, checks AL for the number
of vector registers used, and adds five double arguments from XMM0-XMM4.
This verifies the SysV caller-side register convention and the AL vector-count
metadata at the boundary.

The tiny SysV entry is assembly rather than a C va_start function. In the
tested Clang toolchain, va_start is rejected inside a function annotated with
the non-default sysv_abi calling convention when targeting Windows. The
workflow includes a negative compile probe for that exact diagnostic so the
limitation is visible rather than silently assumed away.

On non-Windows local smoke runs, the Windows variadic callback is a fixed
result stub because the host compiler cannot execute the Microsoft va_list
implementation. The authoritative va_start/va_arg test is the Windows CI run.

## Why a generic variadic trampoline is not enough

Unlike a fixed prototype, a variadic call has no complete argument-type list
at the function-pointer boundary. The bridge must know which arguments are
integer, pointer, or floating-point values, how many are assigned to registers,
and where stack overflow arguments begin. Windows varargs also duplicates
floating-point register values into general-purpose registers. A generic
untyped thunk cannot infer these facts from the raw argument registers.

Consequently, real variadic imports need symbol-specific adapters or a
well-defined format/schema-driven marshaling layer. printf-like functions
must be treated as a separate compatibility surface, not as ordinary fixed
function calls.

## Validation and limits

The Windows 2025 workflow builds and runs the mixed-direction variadic probe,
emits assembly, captures the compiler diagnostic for the unsupported SysV
va_start form, and uploads all evidence.

This stage covers five double arguments, Windows register duplication and
stack varargs, the SysV AL vector-register count, and the supported Windows
va_list consumption path. It does not implement a production variadic
trampoline, format-string parser, vector varargs, long double, C++ ellipsis
semantics, or framework-specific variadic APIs.

No authentic Xcode binary is loaded or executed.

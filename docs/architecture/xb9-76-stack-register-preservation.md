# XB9-76: Verify SysV/Win64 stack rules and nonvolatile register preservation

## Goal

XB9-74 and XB9-75 established compiler-generated transitions for integer,
floating-point, and aggregate values. This stage checks obligations that are
easy to miss in a real guest/host bridge: callee-saved register preservation,
entry stack alignment, and the Windows x64 32-byte home/shadow area.

## Windows nonvolatile registers across a SysV guest call

The SysV ABI permits a callee to clobber RDI, RSI, and XMM6 through XMM15.
Those same registers are nonvolatile under the Microsoft x64 ABI. A Windows
caller that enters a SysV guest must therefore preserve its live Windows
values around that call.

The Windows-ABI test function pins sentinel values in RDI, RSI, and XMM6
through XMM15, calls a SysV guest function that deliberately overwrites all
of those registers, and checks that every sentinel is still present.

This directly tests the compiler-generated Windows-caller to SysV-callee
transition, including the extra preservation requirement created by the
different nonvolatile-register sets.

## Stack alignment and Windows home space

Both ABIs require a 16-byte-aligned stack immediately before a call. After
the return address is pushed, a callee observes RSP equal to 8 modulo 16.
A naked SysV guest entry reports its actual entry RSP alignment.

Windows x64 additionally requires the caller to reserve 32 bytes of home
space for the callee's four register-argument slots. A naked Windows callback
checks its entry alignment, writes a distinct 64-bit marker into each of the
four home slots, reads them back, and returns success only if the slots are
available and unchanged.

The Windows callback is invoked by a SysV guest function, so this verifies
that the cross-ABI call generated for an ms_abi function pointer supplies
the Windows-specific home area.

## Implementation and validation

The probe uses sysv_abi and ms_abi function pointer types, a noinline guest
clobber function, and leaf naked entry probes for exact stack inspection.
The Windows 2025 workflow builds an optimized executable with warnings as
errors, emits an unoptimized assembly listing, runs the executable, and
uploads the binary, assembly, and captured success marker.

Local Clang 17.0.0 execution passed the register, alignment, and shadow-space
checks. Windows CI is the authoritative check for the Microsoft x64 host.

## Explicit limits

This verifies the selected GPR and XMM preservation set, the two callee-entry
stack alignment observations, and the 32-byte home area. It does not yet
validate vector/AVX register state, unwind metadata across mixed-ABI frames,
exceptions, variadic calls, callbacks retained asynchronously, TLS, or
Darwin process startup.

The tested transitions are still compiler-generated ABI calls, not a
production import trampoline integrated with the Mach-O loader. No authentic
Xcode binary is loaded or executed.

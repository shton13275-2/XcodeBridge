# XB9-113: Generic SysV INTEGER+SSE aggregate returns

## Scope

Extend the generic Win64 hidden-result bridge to 16-byte SysV aggregate returns classified INTEGER + SSE.

## ABI translation

The Windows x64 target returns the 16-byte user-defined type through the hidden result pointer in RCX. The generic entry context receives the two fields in its aligned scratch result buffer. It copies the first eightbyte into the SysV RAX staging slot and the second eightbyte into the low 64 bits of XMM0.

The return validator checks that the actual signature planner locations are INTEGER register 0 for the first eightbyte and SSE register 0 for the second. Existing INTEGER+INTEGER (RAX/RDX), SSE+INTEGER (XMM0/RAX), SSE+SSE (XMM0/XMM1), and MEMORY-class sret paths remain intact.

## Validation

The Windows runtime-application probe defines a two-field structure containing an integer followed by a double. It builds and checks the real classifier and signature plan, invokes the application-owned generic thunk, folds RAX and XMM0 into a scalar fingerprint, and verifies callback count, root/dependency import binding, W^X protection, and release after unmapping.

## Limits

This covers the 16-byte INTEGER+SSE layout only. AVX/YMM, SSEUP, vector returns, larger non-memory register-return shapes, and cross-ABI exception propagation remain unsupported. Tests use Mach-O fixtures and Windows-native ABI probes, not Xcode or Apple frameworks.

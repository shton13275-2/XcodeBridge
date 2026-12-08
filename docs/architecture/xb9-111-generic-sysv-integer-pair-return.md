# XB9-111: Generic SysV INTEGER+INTEGER aggregate returns

## Scope

Extend the generic Win64 hidden-result bridge to one additional 16-byte SysV register-return class: an aggregate classified INTEGER + INTEGER.

## ABI translation

The Windows x64 target returns a 16-byte user-defined structure through a hidden result pointer. The generic entry context already supplies its aligned return scratch buffer through RCX. This milestone maps the first eight bytes of that buffer into SysV RAX and the second eight bytes into SysV RDX.

The return snapshot now reserves a second integer result slot at offset eight while preserving the XMM0 snapshot at offset 16. Both fixed-context and TLS gateway assembly paths load RDX from that slot before returning to the SysV caller. The 16-byte SSE+INTEGER and SysV MEMORY-class return paths remain supported.

## Validation

The Windows runtime-application test defines a two-field INTEGER+INTEGER structure, builds its return plan with the real classifier and signature planner, and asserts the SysV return locations are RAX and RDX. It calls the generated per-symbol thunk through a Win64 wrapper that combines both registers into a scalar fingerprint, verifies the callback result, checks shared root/dependency import binding, and confirms thunk release after image unmapping.

## Limits

This covers only 16-byte INTEGER+INTEGER UDT returns. INTEGER+SSE, SSE+SSE non-vector UDTs, vector returns, larger register-class returns, SysV MEMORY-class results beyond the 256-byte scratch limit, and cross-ABI exception propagation remain unsupported. The tests use Mach-O fixtures and Windows-native ABI probes, not Xcode or Apple frameworks.

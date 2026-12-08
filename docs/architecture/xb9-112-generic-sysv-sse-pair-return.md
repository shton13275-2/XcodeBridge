# XB9-112: Generic SysV SSE+SSE aggregate returns

## Scope

Extend the generic Win64 hidden-result bridge to one additional 16-byte SysV register-return class: an aggregate classified SSE + SSE.

## ABI translation

The Windows x64 target returns a 16-byte user-defined structure through the hidden result pointer in RCX. The gateway-owned aligned scratch buffer receives both fields. The first eight bytes are copied to the SysV XMM0 staging slot and the second eight bytes to XMM1.

Because the TLS gateway's temporary return snapshot grows from 32 to 48 bytes, its reserved local stack area grows from 256 to 272 bytes. The original incoming SysV stack-argument pointer is correspondingly recalculated, keeping the snapshot separate from the saved nonvolatile register and preserving 16-byte alignment at the helper call. The fixed-context gateway loads XMM1 from the appended context result slot.

## Validation

The Windows runtime-application probe builds a two-double aggregate descriptor with the real classifier and signature planner, confirms SSE return locations XMM0 and XMM1, calls the generated per-symbol thunk, folds the two returned lanes into a scalar fingerprint, and verifies callback count, root/dependency import binding, W^X protection, and thunk release after unmapping.

## Limits

This covers only 16-byte SSE+SSE UDT returns. AVX/YMM vectors, SSEUP/multi-lane vector returns, INTEGER+SSE, and larger non-memory register return classes remain unsupported. The test runs Mach-O fixtures and Windows-native ABI probes, not Xcode or Apple frameworks.

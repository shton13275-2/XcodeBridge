# XB9-110: Generic SysV MEMORY-class aggregate returns

## Scope

Extend the XB9-109 generic hidden-result path to SysV MEMORY-class return values. The integration fixture uses a 40-byte structure and one ordinary integer argument.

## ABI translation

The SysV caller passes its destination pointer in RDI. The signature planner reserves that register, so the first ordinary guest argument is placed in RSI. The generic entry gateway captures both values before calling helper code.

On Win64, the target also uses an indirect result pointer, supplied in RCX. The gateway-owned aligned scratch buffer receives the callback result; the ordinary user argument is shifted to the next Win64 positional slot (RDX in the one-argument fixture). After the callback, the gateway copies the complete result bytes into the caller's SysV destination and returns that original destination pointer in RAX, as required by the SysV MEMORY-class result convention.

The existing 16-byte SSE+INTEGER return path remains unchanged and still maps its fields to XMM0 + RAX.

## Validation

The Windows runtime-application probe builds the 40-byte return and pointer-sized input descriptors using the real classifier and signature planner. It asserts MEMORY classification, hidden-result register allocation and the first user's RSI placement. It then invokes the generated generic import thunk through a Win64 wrapper, checks the returned pointer, every result word, callback count, shared root/dependency import selection, W^X protection, and release after image unmapping.

## Limits

The return scratch is bounded by the existing 256-byte entry argument limit. The guest-provided RDI destination must point to writable storage for the full classified result size. This does not add arbitrary pointer validation or memory protection. Larger-than-256-byte returns, AVX/YMM/vector returns, other register-pair aggregate returns, variadic signatures and cross-ABI exception propagation remain unsupported. Xcode and Apple frameworks are not executed by these fixtures.

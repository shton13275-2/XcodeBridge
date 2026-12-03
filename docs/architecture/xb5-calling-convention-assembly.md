# XB5-6: Swift calling-convention assembly evidence

## Goal

Capture unoptimized x86_64 assembly for a small set of Swift functions exposed through stable C-callable entrypoints. Each `@_cdecl` entrypoint forwards into a native Swift function, allowing the generated thunk to be inspected at the C/Swift boundary.

## Probe signatures

- Two Int64 arguments returning Int64.
- Mixed Int64, Float, and Double arguments returning Double.
- Six Int64 arguments returning Int64.

The probe uses `-Onone` and `@inline(never)` so the compiler retains separate entrypoint and native Swift function bodies for inspection.

## Evidence capture

Windows Swift CI emits `swift-calling-convention-probe.s` for `x86_64-unknown-windows-msvc`. Darwin Swift CI emits the same source for `x86_64-apple-macosx13.0`. The Python inspector extracts the three stable C entrypoint thunk bodies, records call targets and register mentions, and uploads a paired JSON report.

## Observed result

CI run [47083293625](https://github.com/shton13275-2/XcodeBridge/actions/runs/47083293625) succeeded for both platform assembly-generation steps, the paired inspector, and the report upload. The Python unit-test run [47083293505](https://github.com/shton13275-2/XcodeBridge/actions/runs/47083293505) also passed.

The uploaded report confirms that all three entrypoint thunks on both targets contain a call to the corresponding mangled native Swift function.

- Darwin thunks use the `.cfi_startproc` / `.cfi_endproc` frame directives. In the captured thunk bodies, the register scanner observes `rbp` and `rsp`.
- Windows thunks use `.seh_proc` / `.seh_endproc` directives. The two-argument and mixed floating-point thunks only expose `rsp` in the captured body; the six-integer thunk additionally uses `r10` and `rax` to move stack-passed arguments before forwarding.
- These are observations of the C-callable forwarding thunks. They do not reveal all argument-register behavior inside the native Swift callee, and the parser's register list is not a complete register-allocation trace.

## External reference

The Windows x64 C ABI uses positional argument registers and stack-passed overflow arguments as documented by Microsoft. This reference describes the C ABI, not Swift's native calling convention: [Microsoft x64 calling convention](https://learn.microsoft.com/en-us/cpp/build/x64-calling-convention?view=msvc-170).

## Interpretation limits

- The extracted bodies are compiler-generated C-entrypoint thunks forwarding into native Swift functions. They are not a complete disassembly of every native Swift function.
- Register mentions are evidence from the exact compiler versions and these signatures only; they must not be generalized to arbitrary signatures.
- Windows Swift 6.4.3 and the Apple-hosted Swift compiler version differ.
- This does not establish general Swift ABI compatibility, Apple ABI implementation on Windows, framework compatibility, or Xcode execution.

## Validation

The assembly job is considered successful only if both targets compile the same source and the inspector finds all three expected thunk labels with at least one call instruction in each body.

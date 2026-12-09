# XB9-116: Apple Objective-C runtime ABI contract (x86_64 Darwin)

## Goal and scope

Define the guest-visible Objective-C runtime contract needed before an
Apple-built x86_64 Mach-O image can safely call into an XcodeBridge runtime
hosted by Windows x64.

This stage is a contract and implementation design based on the repository's
existing compiler-code-generation, ABI gateway, runtime-candidate and
framework evidence. It does not implement Apple's runtime, inspect private
runtime state, or claim that an Apple Objective-C binary has executed on
Windows.

The scope is **x86_64 macOS/Darwin guest code hosted by Windows x64**. ARM64
execution is explicitly out of scope. A future target release must be pinned
before turning any conditional symbol or layout into a mandatory requirement.

## 1. Evidence used

The following repository evidence is relevant:

- `docs/architecture/xb9-73-objective-c-message-dispatch-abi.md` compares
  compiler-generated Apple Darwin and Windows GNUstep dispatch sequences.
  The Apple x86_64 output uses `objc_msgSend` and
  `objc_msgSendSuper2`, passing receiver/selector in RDI/RSI. The tested
  Windows GNUstep outputs use the Microsoft x64 convention (RCX/RDX) and
  lookup-based super dispatch.
- `docs/architecture/xb9-74-sysv-win64-call-gate.md` validates a bounded
  SysV guest entry calling a Win64 host callback, including stack arguments.
- `docs/architecture/xb9-105-thunk-tls-reentrancy.md` documents the
  descriptor-driven per-symbol SysV entry gateway, TLS invocation contexts,
  register capture, stack materialization and reentrancy handling.
- XB9-109 through XB9-113 exercise selected aggregate argument and return
  shapes, including hidden-result buffers and 16-byte register-return cases.
- `docs/architecture/xb9-apple-runtime-contract-diff.md` documents the
  distinction between Apple's public runtime contract and the GNUstep/
  libobjc2 ABI and implementation.
- `docs/architecture/xb9-12-windows-objc-runtime-report.md` records the
  exact tested Windows GNUstep runtime identity and selected capabilities.
- `docs/architecture/xb9-114-framework-dependency-inventory.md` adds static
  correlation of discovered framework paths and Mach-O dependency edges;
  it has not yet been run on a genuine Xcode.app.

These are bounded observations. Compiler-generated assembly is not a live
Apple runtime test; GNUstep test success is not Apple runtime compatibility.

## 2. Guest ABI invariants

For the current x86_64 Darwin target, the runtime boundary must preserve the
call-site ABI chosen by the Darwin compiler.

| Item | Contract requirement |
|---|---|
| Guest function ABI | System V AMD64 / Darwin x86_64 |
| Integer/pointer argument registers | RDI, RSI, RDX, RCX, R8, R9 |
| Floating/vector argument registers | XMM0-XMM7 for the supported baseline; wider vector state requires separate verified coverage |
| Stack arguments | Preserve the exact guest stack layout and argument offsets; the call-site return address remains at the original entry stack |
| Variadic metadata | Preserve AL's vector-register count when the call form uses the SysV variadic convention |
| Stack alignment | Restore the required guest alignment before transferring control to an IMP |
| Callee-saved registers | Preserve the guest ABI's nonvolatile state across any host helper call |
| Return registers | Do not rewrite the IMP result; support the selected integer, SSE, aggregate, floating and indirect-result conventions |
| Hidden result pointer | Preserve its call-site position and the result-buffer contents for the selected Darwin return convention |
| Thread state | Keep dispatch scratch state private to the current thread and support recursive sends without reusing active state |

The ordinary Objective-C receiver and selector occupy the first two integer
argument registers in the compiler-generated x86_64 Darwin call sites observed
by XB9-73. Other method arguments follow the normal function ABI for the
method's actual type. They are not all necessarily integer-register values.

The runtime must not assume every message has the same signature. The compiler
uses the selected method declaration to lower each call site, even though the
linker sees the same message-send entry symbol.

## 3. Why objc_msgSend needs a dedicated dispatch entry

The existing descriptor-driven import thunks are designed around a known
signature: a binding descriptor records argument classifications, register
locations, stack placements and return classification. That is appropriate
for a C import whose signature is known to the bridge.

`objc_msgSend` is different:

1. The call-site method signature determines the actual argument and return
   ABI, but the imported symbol itself is shared by many signatures.
2. The receiver's runtime class and selector determine the implementation
   pointer (IMP) at execution time.
3. Inheritance, class methods, caches, dynamic method resolution and
   forwarding can change which IMP is selected.
4. The return must obey the caller's statically selected ABI without a
   generic C wrapper guessing the return type.

Therefore, a single fixed-signature Win64 import thunk is not a correct
implementation of general `objc_msgSend`.

### Required high-level dispatch path

The proposed boundary is:

1. Enter a dedicated guest-facing `objc_msgSend` shim using the SysV AMD64
   entry convention.
2. Capture the original guest argument state needed by the host resolver:
   GP argument registers, XMM argument registers, AL, original RSP and the
   untouched stack-argument area. Retain any wider state once a target method
   requiring it is in scope.
3. Call a host-side resolver using an explicit Win64 helper boundary and
   private scratch/shadow space. The resolver receives the receiver, selector,
   runtime context and any required dispatch flags.
4. Resolve the correct IMP or the appropriate forwarding path. The resolver
   returns a guest-callable code address plus a status; it must not consume or
   reinterpret the method's remaining arguments.
5. Restore the original SysV argument registers and original guest stack
   position, then tail-transfer to the selected IMP.
6. Let the IMP return directly to the original guest caller. The dispatch shim
   must not truncate, reclassify or otherwise rewrite the return value.

This is an architectural contract, not an implemented path. It requires a
purpose-built assembly gateway and runtime resolver. Existing per-symbol
thunks may be reused for ordinary fixed-signature runtime C functions, but
they do not replace the message-send entry.

The implementation must keep host helper stack space separate from the
guest's original stack arguments. Any assembly helper that adjusts RSP must
restore it exactly before the tail transfer. The shim also needs valid Windows
unwind metadata for its own host-side frames; exception propagation through
the boundary is a separate gate below.

## 4. Message-send entry points

| Entry point / family | Role | Contract status for this stage |
|---|---|---|
| `objc_msgSend` | Ordinary instance/class message dispatch | Required core entry for the tested Darwin x86_64 compiler output; implementation absent |
| `objc_msgSendSuper2` | Super dispatch using the modern super lookup form | Required core entry for the tested Darwin x86_64 compiler output; implementation absent |
| `objc_msgSend_stret` and super stret variants | Structure-return dispatch where the selected compiler/target ABI emits a dedicated entry | Conditional; must be confirmed from assembly for the pinned deployment target |
| `objc_msgSend_fpret` | Special floating return dispatch on targets that require it | Conditional; must be confirmed from assembly and return ABI tests |
| Forwarding entry / method forwarding | Receives messages without a directly resolved implementation | Required for semantic completeness when the target exercises forwarding; not implemented by the current call gate |

Do not export every historical entry-point spelling merely because it exists
in a header or older ABI. The pinned compiler's emitted calls, load commands,
undefined symbols and method signatures decide which entries are required.

### objc_msgSendSuper2 input

The first guest argument is a pointer to the public `objc_super` descriptor;
the second is the selector. The resolver must follow the exact
`objc_msgSendSuper2` lookup-start semantics for the selected runtime ABI.
It must not treat the descriptor as a normal receiver object or simply repeat
ordinary lookup from the receiver's dynamic class.

### Nil receiver

A nil receiver must not result in a host dereference. The result must match
the method call's ABI: zero in the applicable integer/SSE return registers,
and a zeroed caller-provided result buffer when the selected ABI uses an
indirect result. Floating/vector/special return cases must be tested
separately. Returning a generic zero scalar for every signature is not enough.

## 5. Runtime metadata and lifecycle contract

Apple documents public runtime types such as `Class`, `SEL`, `Method`,
`Ivar` and `Protocol` through APIs. Their internal object/metadata
representations must be treated as opaque unless a specific public ABI
requirement has been established.

The compatibility layer needs to consume compiler-emitted Objective-C image
metadata and create a guest-visible runtime registry. Required metadata
families to inventory from each pinned Mach-O image include:

- class and metaclass definitions/references;
- category definitions and category-to-class attachment;
- selector references and method-name strings;
- method lists, type encodings and implementation addresses;
- protocol definitions/references and adopted protocol lists;
- instance-variable layouts and non-fragile ivar offset information;
- image-level class/category registration lists and any runtime initializer
  references used by the selected toolchain.

Mach-O section names and record formats must be confirmed against the public
ABI/toolchain evidence for the selected target. Do not copy libobjc2 private
metadata structures or infer Apple private layout from symbol names.

### Lifecycle ordering

The runtime contract must eventually cover:

1. Image metadata registration before application code references classes or
   selectors from the image.
2. Category attachment and method-list visibility before normal dispatch.
3. Required `+load` execution in the ordering required by the target ABI.
4. Thread-safe, once-only `+initialize` behavior before the first relevant
   class use, including reentrant initialization.
5. Class realization, superclass/metaclass relationships and selector
   canonicalization.
6. Safe teardown only after no guest code can reach the image's class,
   method, selector or IMP records.

The current loader work inventories and maps images but does not establish
complete Objective-C image registration, `+load` ordering or
`+initialize` semantics. This lifecycle is a major implementation gap.

## 6. Runtime API and data contract inventory

The following is a candidate contract checklist, not a claim that every symbol
is imported by Xcode. Exact symbol requirements must be derived from the
pinned binary's symbol/bind/metadata inventory.

| Family | Candidate public entry points / types | Required tests |
|---|---|---|
| Identity and selectors | `objc_getClass`, `objc_lookUpClass`, `objc_getMetaClass`, `sel_registerName`, `sel_getUid`, `sel_getName`, `sel_isEqual` | Uniqueness, missing names, class/metaclass relationships, selector identity across images |
| Method lookup and dispatch | `objc_msgSend`, `objc_msgSendSuper2`, `class_getInstanceMethod`, `class_getMethodImplementation`, `method_getTypeEncoding` | Inheritance, override, class methods, super lookup, cache invalidation, forwarding |
| Class/protocol metadata | `objc_getClassList`, `objc_copyClassList`, `class_getName`, `class_getSuperclass`, `class_copyMethodList`, protocol lookup/introspection functions | Image registration, metadata visibility, protocol conformance, ownership of returned arrays |
| Dynamic class mutation | `objc_allocateClassPair`, `objc_registerClassPair`, `class_addMethod`, `class_replaceMethod`, `method_setImplementation` | Registration lifecycle, method replacement, cache invalidation, repeated operations |
| ARC and autorelease | `objc_retain`, `objc_release`, `objc_autorelease`, `objc_autoreleaseReturnValue`, `objc_retainAutoreleasedReturnValue`, `objc_retainAutoreleaseReturnValue`, `objc_storeStrong` | Lifetime, autorelease-pool boundaries, return-value handoff, deallocation and reentrancy |
| Weak references | `objc_initWeak`, `objc_storeWeak`, `objc_loadWeakRetained`, `objc_destroyWeak`, `objc_copyWeak`, `objc_moveWeak` | Zeroing, object destruction races, repeated stores, ownership and thread safety |
| Associated objects | `objc_getAssociatedObject`, `objc_setAssociatedObject`, `objc_removeAssociatedObjects` | Association policies, replacement, removal, object teardown and concurrent access |
| Blocks | `_Block_copy`, `_Block_release`, block invoke pointer and descriptor/copy/dispose helpers | Stack-to-heap copy, captured object ownership, byref forwarding, callback ABI |
| Exceptions | `objc_exception_throw`, Objective-C personality/landing-pad integration and compiler-emitted catch/rethrow references | Catch, rethrow, cleanup, destructor order and unwind across guest/host boundary |
| Runtime support | `objc_setAssociatedObject` policy, autorelease pool push/pop and runtime initialization entry points emitted by the selected compiler | Startup/teardown, nested pools, thread-local state and failure paths |

The list is deliberately a checklist. Symbol spelling, availability,
weak-import status, architecture, function prototype and exact runtime
semantics must be validated against the target binary and public declarations
before implementation.

## 7. ABI-sensitive types and calling conventions

The guest-visible definitions must be target-specific and must not reuse
Windows declarations by accident.

- `id`, `Class`, `SEL`, `IMP` and object references are pointer-sized on
  this x86_64 target, but their values refer to guest runtime objects/code.
- `BOOL` must follow the pinned Apple macOS header/compiler contract. The
  repository's pinned comparison records Apple's x86_64 public header path
  using signed-char BOOL, whereas the tested libobjc2 Windows default
  configuration can select int unless strict-compatibility configuration is
  enabled. A typedef match alone is not full ABI compatibility.
- Method type encodings must be retained exactly and interpreted in the
  context of the target's ABI, including hidden result arguments, aggregate
  classifications, variadic status and special returns.
- C runtime APIs with fixed known prototypes can use signature-specific
  SysV-to-Win64 import bridges after their exact signature is verified.
- Guest IMPs and guest callbacks must never be called with the Win64 convention
  merely because the host process is Windows.

## 8. Explicitly unsupported or unverified behavior

| Area | Current evidence / gap | Required promotion evidence |
|---|---|---|
| Generic message-send dispatch | Compiler codegen is observed; no Apple-compatible `objc_msgSend` shim/resolver exists | SysV entry capture, lookup, nil path, tail-transfer and return-preservation tests |
| Super dispatch | Apple compiler emits `objc_msgSendSuper2`; no Apple-compatible resolver exists | Correct lookup-start semantics, inheritance tests and assembly verification |
| Full dynamic method signature | Existing import thunks use predeclared signature descriptors; message sends are call-site-specific | Dynamic dispatch entry that preserves arbitrary supported ABI argument state |
| Aggregate returns | XB9-109..113 cover selected known aggregate forms in the generic C bridge | Objective-C message-site tests for every required return class and stret/fpret path |
| Variadic methods | General variadic forwarding/va_list ABI is not established for Objective-C dispatch | Compiler-generated Darwin call-site evidence and va_list/AL preservation tests |
| AVX/YMM and extended vector arguments | Existing entry capture documents baseline XMM capture, not complete upper-vector preservation | Target-specific vector ABI fixtures and OS-enabled extended-state validation |
| x87 / long double | A separate ext80 conversion/callback path exists; its use by Objective-C message-send variants is not established | Darwin codegen/return test and integrated Objective-C dispatch probe |
| ARC/autorelease | GNUstep capability reports and source-level comparison only | Apple-ABI call-site inventory plus focused lifetime/return-handoff tests |
| Weak references | API/capability declarations do not prove matching zeroing or race semantics | Behavioral and concurrency tests against an authorized reference environment |
| Associated objects | Candidate API and GNUstep capability exist; Apple semantics are unverified | Ownership, policy, teardown and concurrency tests |
| Blocks | Separate copy/release symbols are known; complete Apple block ABI integration is absent | Descriptor/layout, captured object, byref and invoke callback tests |
| Runtime image registration | Mach-O images can be inventoried/mapped in bounded cases; Objective-C image lifecycle not implemented | Class/category metadata parser, registration transaction and ordering probes |
| `+load` / `+initialize` | No end-to-end Apple-compatible lifecycle evidence | Ordering, once-only, recursive and multithreaded initialization tests |
| Exceptions/unwinding | Current Win64 invoke boundary explicitly does not allow exceptions to cross the assembly boundary | Compatible unwind metadata/personality handling and end-to-end cross-boundary tests |
| Private class/runtime layout | No public guarantee of internal layout; do not infer it | Avoid dependence or isolate any separately licensed, validated target-specific requirement |

## 9. Required implementation split

Do not implement all runtime entry points in one generic C function. Split the
runtime into independently testable components:

1. **Image metadata reader:** parse the selected image's Objective-C metadata
   sections and symbol/fixup relationships without mutating guest memory.
2. **Runtime registry:** own class, metaclass, selector, protocol, category,
   method and image records with explicit guest-address mapping.
3. **Guest dispatch shim:** assembly entry points for ordinary and super
   message sends; preserve guest argument state and tail-transfer to guest IMP.
4. **Host resolver:** lookup, cache, method replacement, initialization and
   forwarding logic, with explicit thread-safety and reentrancy rules.
5. **ARC/weak/associated-object support:** independent ownership tables and
   focused lifetime/concurrency tests.
6. **Blocks bridge:** block object and descriptor ABI plus callback lifetime.
7. **Exception integration:** only after an explicit cross-runtime unwind
   design; never silently catch and discard a guest exception.
8. **Runtime C function imports:** use signature-specific import bridges only
   for fixed-prototype functions and verified signatures.

The first implementation vertical slice should be deliberately narrow:
register one synthetic guest class, register one selector and method
implementation, send an ordinary message, and verify the IMP receives
receiver/selector plus a mix of integer and floating arguments unchanged and
returns a known result. Then add nil receiver and super dispatch. No Apple
runtime or Xcode binary is needed for this controlled fixture; its result
would validate only the XcodeBridge-designed runtime shim.

## 10. Promotion gates

| Gate | Required demonstration | Status after XB9-116 |
|---|---|---|
| O0 — compiler contract | Pinned Darwin codegen output and target ABI facts recorded | Existing partial evidence from XB9-73 |
| O1 — metadata contract | Required image sections, records and relocations inventoried | Not complete |
| O2 — ordinary dispatch | SysV-preserving `objc_msgSend` resolver and tail dispatch pass fixtures | Not implemented |
| O3 — super dispatch | Correct `objc_msgSendSuper2` behavior passes fixtures | Not implemented |
| O4 — runtime lifecycle | Image registration, categories, `+load` and `+initialize` pass ordering/concurrency tests | Not implemented |
| O5 — ownership | ARC, autorelease, weak references, associated objects and blocks pass focused tests | Not implemented |
| O6 — exceptions | Guest exceptions unwind through supported frames without corruption | Blocked / not implemented |
| O7 — Apple interoperability | A lawfully obtained, pinned Apple-built Mach-O runtime fixture executes against the compatibility runtime | Not demonstrated |

No gate is promoted by GNUstep tests alone. An XcodeBridge-owned synthetic
fixture can validate the shim architecture, but only an Apple-built fixture
can establish Apple-binary interoperability.

## 11. Next engineering step

**XB9-117 should begin with the smallest executable dispatch prototype, not a
large Foundation implementation.**

Recommended order:

1. Add a dedicated x86_64 SysV Objective-C message entry stub that preserves
   GP/XMM arguments, AL, original stack arguments and the caller's return
   address.
2. Add a Win64 resolver helper for a synthetic, immutable class/method table.
3. Return a guest IMP pointer, restore the original frame and tail-transfer.
4. Verify ordinary dispatch, nil receiver, superclass dispatch, recursion,
   concurrent sends and representative return classes.
5. Only then connect real Mach-O Objective-C metadata registration and the
   ARC/Foundation symbol surface.

The initial prototype must explicitly fail closed for unsupported signatures
and must never call a guest IMP using the Win64 calling convention.

## Completion criteria

XB9-116 is complete when this target-scoped contract, evidence matrix,
dispatch design, unsupported-feature list and promotion gates are committed.
This completion means the implementation target is specified; it does not
mean an Objective-C runtime has been implemented or Apple compatibility has
been achieved.

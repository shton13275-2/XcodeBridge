# XB9-10: Objective-C runtime reflection contract probe

## Purpose

Exercise a bounded set of public Objective-C runtime reflection APIs documented by Apple, using the exact GNUstep/libobjc2 runtime built by the pinned headless workflow.

This stage moves from AppKit-inspired UI behavior to the runtime layer. It checks observable behavior for class registration, superclass relationships, metaclass discovery, inherited method lookup, locally implemented method enumeration, method encodings, instance-variable metadata, instance sizing, and message dispatch.

## Apple public contract basis

Apple's Objective-C Runtime Reference documents these behaviors:

- `objc_getClass` obtains a registered class by name.
- `class_getName` returns a class name, and `class_getSuperclass` returns the superclass.
- `object_getClass` returns the class of an object; when given a class object it returns its metaclass.
- `class_isMetaClass` identifies a metaclass.
- `class_getInstanceMethod` searches the class and its superclasses.
- `class_copyMethodList` lists methods implemented by the specified class and excludes superclass implementations; the returned array must be freed.
- `class_getClassMethod` retrieves a class method.
- `method_getName`, `method_getNumberOfArguments`, and `method_getTypeEncoding` expose method metadata.
- `class_getInstanceVariable`, `ivar_getName`, `ivar_getTypeEncoding`, and `ivar_getOffset` expose instance-variable metadata.
- `class_getInstanceSize` reports the instance size.

References:

- Apple Objective-C Runtime: https://developer.apple.com/documentation/objectivec/objective-c-runtime
- Apple `class_getInstanceMethod`: https://developer.apple.com/documentation/objectivec/class_getinstancemethod(_:_:)
- Apple `class_copyMethodList`: https://developer.apple.com/documentation/objectivec/class_copymethodlist(_:_:)
- GNUstep libobjc2 runtime API header: https://github.com/gnustep/libobjc2/blob/master/objc/runtime.h
- GNUstep libobjc2 API notes: https://github.com/gnustep/libobjc2/blob/master/API

## Probe coverage

The executable defines a base class and a derived class, then checks:

1. Both classes are registered and the child reports the expected superclass.
2. A class object resolves to a metaclass.
3. Inherited instance methods are discoverable with `class_getInstanceMethod`.
4. `class_copyMethodList` includes the child-owned method but excludes the inherited base method.
5. Method selector, argument count, and type-encoding metadata are available.
6. An inherited class method is discoverable through `class_getClassMethod`.
7. Instance-variable name, type encoding, offset, and enclosing instance size are internally consistent.
8. An allocated instance reports the expected class and dispatches both child and inherited methods.

The CI probe compiles with warnings treated as errors and emits:

`XB9_GNUSTEP_RUNTIME_REFLECTION_CONTRACT_OK`

## Interpretation

A pass establishes only that this pinned GNUstep/libobjc2 build satisfies these selected observable runtime contracts on Ubuntu 24.04. It does not compare output against a live Apple runtime, Apple SDK headers, or Apple binaries.

In particular, this probe does not establish:

- Apple's Objective-C runtime ABI or private metadata layout;
- byte-for-byte equality of method encodings or instance layouts across platforms;
- ARC, weak-reference, associated-object, block, exception, or concurrency equivalence;
- compatibility with Apple-compiled Mach-O objects;
- Foundation, CoreFoundation, AppKit, dyld, or Darwin service compatibility;
- Xcode launch or build compatibility on Windows.

The test uses GNUstep/libobjc2 only. It downloads no Apple SDK, Xcode package, Apple framework binary, or private Apple component.

## Validation status

**Verified pass:** GitHub Actions run [#47603850317](https://github.com/actions/runs/47603850317), head SHA `1d80cfbb94dff1442251c796b258498390b61b15`, completed successfully. The Ubuntu 24.04 / Cairo / Xvfb job completed all 21 substantive steps, including the runtime-reflection probe, and emitted `XB9_GNUSTEP_RUNTIME_REFLECTION_CONTRACT_OK`. The pinned upstream GNUstep GUI suite reported **4,940 passed, 6 skipped sets, 0 failed**, ending with `All OK!`. Logs artifact: [15968148720](https://github.com/actions/runs/47603850317/artifacts/15968148720).

This validates the selected GNUstep/libobjc2 behavior on Ubuntu 24.04 only; it is not an Apple-runtime comparison.

## CI setup correction

The first PR run reached the new runtime-reflection step after the pinned GNUstep build, upstream GUI suite, and XB9-4 through XB9-9 probes had passed. It exited before compiling the new probe because the step enabled Bash `nounset` (`set -u`) while sourcing GNUstep's `GNUstep.sh`; that script reads the shell-specific `ZSH_VERSION` variable, which is unset in Bash. The workflow step now uses `set -eo pipefail`, matching the other GNUstep probe steps. The fresh run [#47603850317](https://github.com/actions/runs/47603850317) subsequently executed the assertions, emitted `XB9_GNUSTEP_RUNTIME_REFLECTION_CONTRACT_OK`, and completed successfully.

# XB6-3/4: Bundle relationships and dyld path-context reporting

## XB6-3 — Bundle containment

The bundle report now associates discovered Mach-O files with containing application, framework, XPC service, extension, plug-in, kernel-extension, XCFramework, and test bundle directories. The relationship is based strictly on filesystem containment. Nested bundle relationships may overlap.

The report does not infer a framework's canonical executable from its directory name and does not parse Info.plist or CFBundleExecutable. A Mach-O file inside a framework is evidence of containment, not proof that it is the framework's loadable primary binary.

## XB6-4 — dyld path-token classification

Static dependency edges distinguish:
- exact install-name matches with matching CPU type/subtype;
- @rpath basename candidates, which remain unconfirmed;
- @rpath references with no basename candidate, which require ordered run-path expansion;
- @loader_path and @executable_path references, which require loader/main-executable context;
- system-prefix dependencies, which are recorded but not opened;
- unresolved, ambiguous, and architecture-mismatch cases.

No token is expanded and no dyld search order is emulated. This is a reporting distinction, not a dyld implementation.

## Validation and limits

Synthetic tests cover framework containment, exact dependency matches, all three common dyld path-token categories, file-size/count limits, and invalid limits. Actual Xcode.app metadata is still needed to validate the observed bundle structure.

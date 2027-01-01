# XB11 — Swift and Foundation compatibility gates

Stacked on verified XB10 commit e4b8cb413c36a12a2544ff95a14436e1a2f2b960 (draft PR #169).
See [XB10 CI](https://github.com/shton13275-2/XcodeBridge/actions/runs/52524866776).
The pinned Nightly, checksum policy and XB9-126 branch are unchanged.

- XB11-1: Record XB10 CI evidence in its architecture documentation.
- XB11-2: Within Darling, check swiftc discovery and a successful version command; a launcher that cannot execute the real compiler is not a pass.
- XB11-3: Compile an original Swift standard-library fixture, verify the output is a 64-bit x86_64 MH_EXECUTE Mach-O, then execute it with the expected exact output and exit code 0.
- XB11-4: Independently compile and run an original Swift Foundation fixture (NSString and Data). No C-only result substitutes for the Swift import and execution.
- XB11-5: Reuse the existing disposable Linux/WSL2 CI installation and XB10 control fixtures. Upload JSON reports with per-command stdout, stderr, exit and timeout. A missing compiler, failed compile, non-Mach-O output, or failed run makes the Swift compatibility job fail; this is evidence of a compatibility gap, not an infrastructure success.

No SDK, Xcode, Apple toolchain, proprietary cache, credentials or external SDK downloads are added.
The guest uses the verified upstream Nightly. The independent cross-build uses the open-source Swift.org Linux distribution.
The [existing Apple SDK license gate](xb7-apple-sdk-license-gate.md) remains authoritative.
No claim of Xcode, AppKit, SwiftUI or iOS support follows from these tests.

## XB11 follow-up and XB12 window test

At [cf4d962](https://github.com/shton13275-2/XcodeBridge/actions/runs/52526012639),
Linux and WSL2 passed the two XB10 controls. Both resolved /usr/bin/swiftc,
then failed its version invocation with exit 1 due to a missing
/Library/Developer/CommandLineTools/usr/bin/xcrun. Both Swift fixtures were blocked.
The verified Dec 28 Nightly has /Library/Developer/DarlingCLT/usr/bin/xcrun and
/usr/bin/swiftc. Its archive listings contain no swift-driver, swift-frontend,
.swiftmodule or .swiftinterface files. We test the alternate developer directory
per process, without switching the default or installing Apple tools.

The combined workflow retains a required guest compiler check. It runs the existing
probe against both original sources and records swift-observation.json. A strict
report job fails if either host cannot run those tests or any report is absent.
The cross-build and AppKit checks run independently of this known failure.

### Cross-build scope

- The [Swift.org Ubuntu 24.04 toolchain](https://www.swift.org/install/linux/ubuntu/24_04/)
  is pinned at 6.3.3-RELEASE x86_64. Its checksum in tests/xb11/cross/install.sh
  comes from an archive verified with the [Swift 6.x release key](https://www.swift.org/keys/active/),
  fingerprint 52BB7E3DE28A71BE22EC05FFEF80A866B47A981F. CI verifies the pin before extraction.
- Run both original sources as Linux controls. Then use Swift's Darwin target
  (x86_64-apple-macosx13) directly. Fetch six public Swift standard-library
  interfaces from the [Darling Swift submodule](https://github.com/darlinghq/darling-swift/tree/23d5126e38f969c9f42b6373b0fb656089145b4f/stdlib-modules)
  pinned by [Darling 589edfaa27](https://github.com/darlinghq/darling/tree/589edfaa27445445949b383bb52ce27e45c2b208).
  Verify each SHA-256 in tests/xb11/cross/interfaces.json before compilation.
  Use these files only inside a temporary build directory.
- For the Foundation test, the project supplies a declaration-only interface
  exposing two members of the resilient CharacterSet type. It supplies no
  implementation. LLD links against small project-authored symbol declarations.
  Inspect the resulting dynamic imports, including the type metadata accessor.
  The actual runtime code must be supplied by Darling on each host.
- The interface covers only the declared subset. These results cannot establish
  general Swift ABI compatibility or support for a complete Foundation module.
- swift-basic uses the unchanged Swift array reduction and print. swift-characters
  imports Foundation and calls CharacterSet.decimalDigits.contains with a digit and a
  letter. The build checks both functions and type metadata. swift-bridge separately sends
  Swift text and bytes through a C adapter to NSString and NSData. These tests are
  distinct from importing the original NSString/Data program using a guest compiler.
- Each host verifies identical executable checksums, the Mach-O header, an exact
  success line and exit 0. The workflow only uploads project fixtures and reports.
  No SDK or third-party runtime is uploaded.

### Previous cross-build observations

In [run 52529052218](https://github.com/shton13275-2/XcodeBridge/actions/runs/52529052218),
both hosts ran the Swift 6.2 basic and bridge probes successfully. The experimental
Linux IR conversion failed on CharacterSet with exit 138 on both hosts. The
direct Darwin build replaces that conversion. The alternate DarlingCLT xcrun
found ld but could not locate swiftc. On Linux the test window was viewable
at 480 by 260 pixels. WSL2 reported an X11 authorization error before display.

### XB12

The independent C/Objective-C test opens AppKit under Xvfb. It creates a named
window and text field, checks title and edited text, observes visibility before
and after hiding, and exits. A separate X11 observer must see that exact title
with IsViewable while it is open. Xvfb runs with TCP disabled. On the
disposable WSL2 runner a dedicated unprivileged user owns the new display,
its temporary X11 credentials and the Darling prefix. Where available,
appkit-window.png captures just the test window. The strict check uses
both AppKit's internal state and X11 visibility. A screenshot alone cannot pass.
This covers a virtual display on the CI host.
Windows desktop integration, input handling and Xcode itself remain untested.

Reproduce on fresh Ubuntu CI hosts with the checked-in workflow. Its Linux build
uses bash tests/xb11/cross/build.sh OUT with XB_SWIFT_BIN set to the pinned
toolchain's usr/bin, and XB_LLD defaults to /usr/bin/lld-18 in Darwin mode. Run the original
XB10 installer on each disposable runtime host before tests/xb11/run_nightly.sh.
Keep runtime and guest compiler reports separate. A missing report fails its check.

### Mach-O import inspection correction

Run 52530989502 passed both Linux controls and linked the basic and CharacterSet Mach-O probes, but the dyld-info output contained no symbol rows and the required symbol checks failed. Inspect undefined imports using llvm-nm in Darwin format instead, retaining all three required CharacterSet symbol checks and the existing runtime gates. This change does not establish runtime compatibility; the next CI run must verify it. No Apple SDK or proprietary runtime is added.

### Verified Linux results after import inspection correction

[Run 52532202026](https://github.com/shton13275-2/XcodeBridge/actions/runs/52532202026) passed the cross-build job. Linux job 162529196152 recorded exit 0 and exact success markers for swift-basic, swift-characters, swift-bridge and the XB12 AppKit window. X11 independently reported IsViewable at 480x260. The guest compiler remains launch_failed: DarlingCLT xcrun cannot find swiftc, and both guest-compiled fixtures remain blocked. WSL2 was still running at the time of this observation. These are limited fixture results, not Xcode support.

### Verified WSL2 results and integration priorities

[Run 52533080094](https://github.com/shton13275-2/XcodeBridge/actions/runs/52533080094) passed the cross-build, Linux and WSL2 jobs and the independent AppKit gate. WSL2 job 162531936568 recorded passing Swift basic, CharacterSet, bridge and AppKit fixtures, including X11 viewability. The guest compiler gate failed on both hosts; DarlingCLT xcrun cannot find swiftc. Keep this gate strict.

Next priorities: evaluate an explicit host Swift/LLVM compiler adapter separately from the guest compiler gate; test WSLg desktop integration on a suitable Windows host; inventory the pinned Darling build for Combine and OpenSwiftUI before adding new dependencies; evaluate LLDB and SourceKit-LSP independently. These are proposed integration tasks, not implemented capabilities. Review upstream licenses and ABI requirements before importing code. Existing Apple SDK restrictions remain unchanged.

### Experimental host compiler adapter (XB11-6)

Use `bash tests/xb11/cross/compile-basic.sh SOURCE.swift OUTPUT` with `XB_SWIFT_BIN` pointing to the pinned Linux Swift toolchain and optional `XB_LLD` pointing to LLD. It generates x86_64 macOS 13 Mach-O CLI executables for supported standard-library-only sources, using the existing verified interfaces and declaration stubs. Compiler/linker errors propagate; temporary files are cleaned. It is not a general SDK, Foundation compiler, or guest swiftc replacement. CI builds the basic fixture through the adapter and uses the existing Linux/WSL2 runtime checks. No Apple SDK is downloaded. Runtime verification is pending.

### XB13 upstream framework inventory

Run 52534640691 passed the adapter cross-build, both host execution jobs and AppKit gate; the guest compiler gate still failed. WSL2 emitted all four expected runtime markers. XB13 adds an inventory-only JSON report on both hosts for Combine, SwiftUI, SwiftUICore, OpenSwiftUI, OpenCombine, AttributeGraph, OpenAttributeGraph, Metal and WebKit. Matching filesystem entries are evidence of presence only, not ABI or runtime compatibility. Missing entries do not fail the existing gates. No new dependencies or Apple SDKs are downloaded. Next: inspect reports and design SDK-free runtime probes for available frameworks.

### XB13 binary inventory

Run 52536351553 detected identical framework names on Linux and WSL2: AttributeGraph, Combine, Metal, SwiftUI, SwiftUICore and WebKit. OpenAttributeGraph, OpenCombine and OpenSwiftUI were not detected under their own names. Both host jobs and AppKit gate passed; guest compiler gate failed. The next report, xb13-framework-binaries.json, checks conventional runtime executable locations under /System, records file size and magic bytes, excludes SDK paths and resolved files outside the installed Darling root. This is binary inventory only; loading and API behavior are not yet tested. No additional dependencies or Apple SDKs are downloaded.

### XB13 isolated runtime loading

The cross-build now generates six independent SDK-free Mach-O programs using the existing libSystem declaration stub. Each calls dlopen with RTLD_NOW (2) for one conventional runtime framework path and emits XB13_LOAD_OK only on success. The existing Linux and WSL2 runner records each result in xb13-framework-loads.json; failures are observational and do not alter the existing guest or AppKit gates. Fixtures are included in the checksum manifest. Loading does not prove API compatibility or GPU rendering. CI verification is pending.

### XB13 verified loads and XB14 device probe

Run 52537859175 verified all six framework loads on both Linux (job 162548777085) and WSL2 (job 162548777209), with exit 0, exact marker and empty stderr. The guest compiler gate remains failed. XB14 adds an independent SDK-free Metal probe resolving and invoking MTLCreateSystemDefaultDevice, requiring a non-null device. Exit 1 indicates load failure, 2 missing symbol, 3 no device. Results are observational; virtual CI may lack a suitable GPU. A device result does not establish hardware acceleration or rendering. No Apple SDK downloads. New probe CI pending.

### XB14 WebKit configuration probe

An independent SDK-free Mach-O fixture loads WebKit, resolves WKWebView and WKWebViewConfiguration Objective-C classes, constructs a configuration and obtains its preferences. It emits XB14_WEBKIT_CONFIG_OK only after these checks. This does not create a web view, render HTML or access the network. Results are observational and CI verification is pending. SwiftUI API execution remains a separate future task requiring verified interfaces and ABI declarations.

### XB14 device and buffer observations

Run 52539649422: WebKit configuration passed both hosts. Metal device returned null on Linux (exit 3), but passed WSL2 with a Vulkan VK_ERROR_INCOMPATIBLE_DRIVER diagnostic for /dev/dri/renderD128. Hardware acceleration is unverified. New independent Metal buffer probe allocates 4096 shared bytes, checks length and contents, and verifies CPU writes/readback. This does not submit GPU commands or prove rendering. CI pending; existing gates unchanged.

### XB14 build correction

Run 52541034664 failed at compilation because the Metal buffer fixture does not use string() or equal() from objc.h and -Werror promotes unused-function warnings. Both optional helpers are now static inline; warning policy is unchanged. Runtime jobs were skipped, so buffer behavior remains unknown. Revalidate before moving to XB15.

### XB15 development tooling baseline

Run 52541962846: WSL2 Metal buffer passed with Vulkan driver diagnostic; Linux returned exit 3 (no device). AppKit passed both; guest compiler gate failed. Linux initial Nightly step took approximately 22m47s, subsequent runtime step 2m11s. XB14 baseline is recorded, not full graphics compatibility. XB15 begins with bounded host --version probes for swiftc, swift-frontend, lldb and sourcekit-lsp, and guest which probes for the latter three. Host report is printed and written to the fixture output; guest report is separate. Discovery/version checks do not establish debugging or LSP functionality. No new dependencies, no Apple SDK downloads, existing gates unchanged. CI pending.

### XB15 protocol and debugger smoke tests

Run 52661127389 confirmed host swiftc, swift-frontend and lldb version commands. SourceKit-LSP rejected --version; use --help instead. Both guests resolved /usr/bin/lldb but not sourcekit-lsp or swift-frontend via which. New probes test guest LLDB --version with default and DarlingCLT developer directories, and host SourceKit-LSP framed JSON-RPC initialize/initialized/shutdown/exit with bounded waits and cleanup. Completion capability advertisement is recorded, not actual completion results. These remain observational, with existing gates unchanged. No proprietary SDK or new dependency. CI pending.

### XB15-4 and XB15-5 — Swift completion, debugging and runtime verification

[Run 52662796643](https://github.com/shton13275-2/XcodeBridge/actions/runs/52662796643)
confirmed host LSP initialization and completion advertisement. On Linux and WSL2,
DarlingCLT xcrun could locate neither swiftc nor lldb. Both hosts passed the
existing AppKit check. The original guest compiler check remains independent.

The new XB15 check uses one project-owned source, `tests/xb11/xb15.swift`.
The pinned Swift 6.3.3 Linux build produces the following evidence.

- `xb15-lsp.json` records a standalone Swift document with a member removed
  after `sample.`. A completion request must return an item that inserts
  exactly `xb15Member` at that position. The client allows three attempts
  for empty or unrelated results, closes the document and requires a clean
  shutdown. Advertising a capability alone is insufficient.
- `xb15-lldb.json` records two separate LLDB sessions. For the Linux ELF
  built with `-g -Onone`, LLDB must stop at a source breakpoint, read
  `observed` as 42 and continue to the program marker and exit 0. The ELF
  stays in the temporary build directory. For the x86_64 Mach-O, LLDB
  must locate main and resolve a breakpoint to an address without launching
  the target. No live Mach-O debugging is exercised.
- The existing checksum manifest includes `swift-xb15`. The Linux and WSL2
  Darling jobs each validate its header and record the output, exit code
  and digest in `xb15-runtime.json`. Both must print `XB15_SWIFT_OK` and exit 0.

The `xb15` report checks the source hashes against the checkout and the three
Mach-O hashes against the build artifact. Missing or mismatched evidence fails
this check. To replay, extract `xb11-swift-fixtures` under `reports/host` and
each `xb11-*-observations` artifact under its own name in `reports/`, then run
`python3 tests/xb11/verify_results.py xb15 reports`. Offline tests run via
`python3 -m unittest discover -s tests -p 'test_xb11*.py'`.

This scope covers host development tools and execution of the project fixture.
It does not establish a working guest toolchain, Xcode startup or SDK support.
The existing Apple SDK policy and the pinned dependencies are unchanged.

### Verified XB15 result

[Run 52667123556](https://github.com/shton13275-2/XcodeBridge/actions/runs/52667123556)
passed [all six XB15 checks](https://github.com/shton13275-2/XcodeBridge/actions/runs/52667123556/job/162991431691).
SourceKit-LSP returned two candidates on the first request, including `xb15Member`.
Host LLDB stopped at line 8 of the native program, read `(Int) observed = 42`,
then continued to the marker and exit 0. It also resolved main in the Mach-O.
Linux and WSL2 each ran that Mach-O with exit 0 and matching SHA-256
`5c9bf8f8eaaef57374b67aa3aecd7060ab29f26809a1f2512e3aa9f265915b17`.
AppKit passed. The guest compiler gate failed on both hosts, with the default
developer directory missing xcrun. Neither guest compiled the Swift sources.

### XB16 — Application bundle and editor integration

This first XB16 experiment combines the static bundle analyzer, a relocatable
framework, a captured completion and a text edit in a real AppKit control on
Darling. All executable and resource inputs are project-owned. The existing
[SDK restrictions](xb7-apple-sdk-license-gate.md) still apply.

1. The Linux build links the editor against a small local dynamic framework
   named `XB16Kit` using `@rpath` and `@executable_path/../Frameworks`.
   The existing analyzer must parse both Mach-O images and match the
   executable's reference to the local install name. Inspect `xb16-bundle.json`.
2. The package contains Info.plist, the incomplete ASCII Swift source, the
   expected source and the insertion text actually returned by SourceKit-LSP.
   A failed or stale completion leaves an empty resource, which fails the edit.
   The fixture manifest covers the executable, framework, plist and resources.
3. Each host relocates the whole app to a temporary directory and launches its
   executable directly under Darling. NSBundle must resolve the app identifier
   and three resources. XB16Kit checks the exact difference and returns the
   insertion position. The editor verifies the draft in an NSTextView, requests
   first responder status and applies one insertion via insertText:replacementRange:.
4. The edited string must match the original Swift source immediately and
   after three seconds of event processing. The independent X11 observer must
   see the XB16 window. The separate `xb16` job requires ordered bundle, edit
   and completion markers, exit 0 and visibility on both hosts.

Use the same build and runtime workflow as XB15. See `xb16-editor.json`
and, when available, `xb16-editor.png` in each runtime artifact. Exit 1 means
AppKit loading failed, 2–4 indicate bundle or resource failures, 5–8 cover
application, view and focus setup, 9 is a failed edit, 10 is a hidden window
and 11 indicates changed text after event processing. Run the offline tests
with `PYTHONPATH=src python3 -m unittest discover -s tests -p 'test_xb16*.py'`.

This tests a recorded completion on an isolated Xvfb display. Live language
server communication from the editor, physical keyboard input, LaunchServices,
WSLg desktop presentation and startup of Xcode remain outside this experiment.

### XB16 — x86_64 executable and library subtypes

[Run 52667936349](https://github.com/shton13275-2/XcodeBridge/actions/runs/52667936349)
parsed two images but failed the exact framework dependency check before the
runtime jobs. The [LLVM 18 Mach-O linker](https://github.com/llvm/llvm-project/blob/llvmorg-18.1.8/lld/MachO/SyntheticSections.cpp)
sets CPU_SUBTYPE_LIB64 on a dynamically linked x86_64-all macOS executable
targeting 10.5 or newer. The XB15 executable header contains 0x80000003.
The matching x86_64-all dylib has subtype 3. The earlier comparison rejected
this pair in both dependency inventory and symbol selection.

The resolver accepts this specific MH_EXECUTE and MH_DYLIB pair for x86_64
dependency matching, preserving the raw subtype and exact FAT header checks.
Other architecture differences, including x86_64h, remain distinct. The tests
cover exact install names, unsupported pairs, FAT slice selection and symbol
resolution. The package log records both raw subtypes and the dependency edge.
Darling still has to load the relocated framework and run the editor.

### XB16 phase 2 — live editor tooling and XPC

The [previous CI run](https://github.com/shton13275-2/XcodeBridge/actions/runs/52668581575)
passed XB15 and XB16 on both hosts. XB16 phase 2 preserves those checks.
The guest compiler check remains strict and failed in that run.

- `xb16-live` creates an NSTextView in Darling and uses a private temporary
  directory visible through /Volumes/SystemRoot. The editor writes its
  actual draft, waits for the host to open it in SourceKit-LSP, changes
  the declared member to xb16LiveMember, and writes the revised text.
  The host sends didOpen and didChange version 2 to one running language
  server. Both completion requests must return the corresponding member.
  The editor applies the second result to the text view and saves its
  actual edited document. The host verifies the exact source, closes the
  language server, invokes the existing SDK-free compiler adapter, checks
  the Mach-O header, runs the generated executable in Darling, then
  acknowledges success to the waiting editor. There is no cached candidate
  fallback. The exchange is bounded and uses atomic file publication.
- The runtime hosts install the existing checksum-pinned Linux Swift toolchain
  in their own temporary directories, and use Ubuntu's LLD. The toolchain
  built for Ubuntu 24.04 is explicitly tested on Ubuntu 26.04. A native
  library incompatibility is a failure, not an excuse to substitute a
  recorded completion. On WSL2 the test runs as the baseline unprivileged
  user. No Apple SDK is used. Run after baseline installation with
  `bash tests/xb16/run_live.sh REPO RESULTS` on a disposable CI host.
- `xb16-xpc` dynamically loads the pinned Darling libxpc at its published
  install path, creates a dictionary containing 41, then creates an
  anonymous listener, endpoint and client. A handler must receive the
  request and create a reply containing 42. The bounded harness requires
  the dictionary and reply markers and process exit 0. This is a same-process
  endpoint test using the real XPC APIs, not a named launchd service or
  separate-process/Xcode XPC compatibility claim. See the pinned
  [Darling libxpc source](https://github.com/darlinghq/darling-libxpc/tree/d22357d130eeee86be96535555b54976b0fac74c).

The separate xb16-live and xb16-xpc report jobs require success on both hosts.
Inspect xb16-live.json and xb16-xpc.json in each observation artifact.
The live fixture exercises programmatic editing and a live request/response
exchange over local files; continuous typing, completion popup UI, general
Swift projects, named XPC services, guest swiftc, WSLg and Xcode remain unverified.
No SDKs, proprietary binaries, credentials or new Apple downloads are added.

The first phase-2 run 52670979078 built both probes but Linux SourceKit-LSP
could not load libxml2.so.2 on Ubuntu 26.04. The runtime installer now
downloads Ubuntu 24.04 libxml2 and libicu74 using Ubuntu's signed package
indexes and extracts them in an isolated temporary directory. Their paths
are supplied only to host development-tool subprocesses. Host packages are
unchanged; no Apple components are involved.

The same run aborted during anonymous XPC listener activation, because
Darling's pinned xpc_connection_create_mach_service(NULL, ..., LISTENER)
does not initialize anonymous server Mach ports. The pinned source routes
xpc_connection_create(NULL, ...) through initAsAnonymousServerWithQueue,
which creates both ports. The probe uses that API and retains its full
reply assertion. Revalidation is required.

The first WSL2 phase-2 run also exhausted storage while unpacking the Linux
Swift distribution. The WSL2 live-only install now skips LLDB, static Swift
libraries and unrelated SwiftPM tools after verifying the full archive checksum.
The build job still installs the full distribution and retains the XB15 LLDB
test. Installation errors clean up the private partial extraction directory.

Run 52671792414 confirmed Linux XPC dictionary and reply success after the
anonymous listener correction. The isolated Noble libraries also enabled
SourceKit-LSP to return two initial completion candidates. The second live
revision did not return the required new member. The next revision mirrors
the saved editor text to the document URI, sends the exact incremental
change to the still-running server, waits between bounded retries and
records the actual labels and edit ranges. No old result is accepted.

Run 52672496899 recorded that SourceKit-LSP repeatedly returned the old
xb15Member after the rename. The pinned
[SourceKit-LSP completion session implementation](https://github.com/swiftlang/sourcekit-lsp/blob/swift-6.3.3-RELEASE/Sources/SwiftLanguageService/CodeCompletionSession.swift)
reuses completion results when URI, completion position and compile command
match. The editor's second revision now also inserts a newline before the
completion site. The host sends both incremental edits and requests at the
new location in the same server process. The final source check includes
the newline. Same-position context invalidation remains a separate issue.

Run 52672496899 passed the XPC reply on both Linux and WSL2, along with the
existing XB15, XB16 and AppKit checks. The compact WSL2 extraction completed
and downloaded the signed Noble dependencies. Its remaining startup error
was missing libncurses.so.6, so the WSL2 setup now installs the native
Ubuntu libncurses6 package and logs ldd for the three Linux tools.

### XB16 live completion recovery

The Linux run 52671792414 reported successful XPC dictionary and reply markers but failed to obtain xb16LiveMember after didChange. WSL2 was cancelled. The live probe now retries with a fresh document URI only after the expected missing-member error. It records revision2_transport as didChange or reopen_new_uri; the latter does not establish incremental synchronization compatibility. Both paths still require the actual new completion, edited source verification, compilation and execution. Validation of this change is pending CI. No Apple SDK or proprietary toolchain is introduced.

### XB16-3: initial IDE framework inventory

Run 52674234923 passed XB16 live editing, host compilation and execution, and XPC on Linux and WSL2. Both live reports recorded didChange, not the fresh-URI fallback. The independent guest compiler gate remains failed. XB16-3 extends the existing inventory with candidate IDE, graphics and simulator framework names (DVTFoundation, DVTKit, IDEFoundation, IDEKit, CoreAnimation, QuartzCore, CoreGraphics, SourceKit, CoreSimulator, MobileDevice). These are research candidates, not a verified Xcode dependency list. The existing binary inventory checks runtime files under /System; absence there does not establish absence from every possible app bundle or shared cache. No Xcode binaries are acquired or executed. CI validation of the expanded inventory is pending.

### XB16-3 inventory results

Run 52675804209 produced matching Linux and WSL2 framework-name inventories. DVTFoundation, DVTKit, IDEFoundation, IDEKit and SourceKit were not found by the name scan. CoreAnimation had no same-named framework; QuartzCore and CoreGraphics were found, as were MobileDevice and CoreSimulator (the latter under /Library/Developer/PrivateFrameworks). These are presence observations, not API compatibility results. SourceKit-LSP host success is independent of guest SourceKit framework presence. XB15, XB16, XB16-live, XB16-xpc and AppKit gates passed; the guest compiler gate failed. Next, inspect explicit application Mach-O inputs and distinguish bundled dependencies from system runtime requirements. No Xcode launch has been verified.

### XB16-3 static launch inventory

Run `PYTHONPATH=src python -m xcodebridge.launch_inventory <explicit Mach-O files>` to classify dependency edges as explicit input matches, unverified system runtime requirements, unresolved relative references or other unresolved references. The report preserves parse errors and never asserts runtime verification. Explicit matches do not establish bundle ownership or actual dyld resolution. No embedded paths are opened automatically. Unit coverage added in tests/test_launch_inventory.py; CI pending. No Xcode input was examined.

### XB16-3 real fixture integration

Run 52677027211 passed the existing AppKit, XB15, XB16, live and XPC gates on both hosts; the guest compiler gate remained failed. The new launch inventory unit tests passed in 52677027315. The editor packaging step now also analyzes the actual generated executable and XB16Kit dylib, requires the explicit framework match and no parse errors, and writes xb16-launch-inventory.json. This is a project-owned fixture, not Xcode. CI validation of this new integration is pending.

### XB16-3 chained symbol diagnostics

Run 52678288314 confirmed the actual editor launch inventory: one explicit framework match, two libSystem system dependency edges, no parse errors. Python, LLVM and Windows API workflows passed; only the independent guest compiler gate failed in the Darling workflow. The launch inventory CLI now accepts --chained-symbols to report chained import metadata per architecture slice using explicit providers and the existing resolver. Duplicate provider install names are excluded and reported. This does not cover legacy bind streams or prove runtime symbol availability; zero imports is not a readiness result. New option validation is pending CI and dedicated fixture coverage.

### XB16-3 symbol inventory fixture

Editor packaging now runs chained_symbol_inventory against the generated executable with the explicit XB16Kit provider and writes xb16-chained-symbols.json. The gate checks that slice reporting works and that runtime verification is not asserted. It does not require nonzero chained imports, so a legacy-bind-only fixture cannot demonstrate chained symbol resolution. CI and nonempty chained-import fixture coverage remain pending.

### Final roadmap decision (2026-12-30)

XB17 is the final numbered development stage, as explicitly directed by the project owner. Remaining roadmap: XB16-3 launch diagnostics; XB16-4 GUI compatibility; XB16-5 actual Xcode startup; XB17 practical IDE functionality (project creation/opening, editing/completion, build/IPA output, debugging, stability and performance). Do not introduce XB18 or further numbered stages. Unfinished requirements and fixes remain within their existing stages; completion requires recorded evidence, not merely a stage label. This is a roadmap decision, not a claim that Xcode currently runs or that all goals are achievable. Existing CI and input constraints remain unchanged.

### XB16-3 diagnostic reporting validation

Run 52679901631 successfully produced the editor chained-symbol report with one slice and zero chained imports. Linux and WSL2 runtime jobs and all feature gates except guest compiler passed. A dedicated unit test now verifies that a mocked missing-symbol resolver result survives report aggregation. This is reporting coverage, not a real nonempty chained-import binary test. CI pending.

### XB16-3 nonempty chained import gate

The build now links a separate static-only editor fixture with LLD -fixup_chains. It requires _xb16_insertion to resolve against the explicit XB16Kit provider and to report dependency_image_not_supplied when that provider is omitted. The normal guest editor is unchanged. This checks missing-provider diagnostics, not a missing export in a present library. The report is xb16-chained-validation.json; linker support and parser results are pending CI.

### XB16-4 GUI compatibility entry

Run 52682373674 confirmed four chained imports and resolved _xb16_insertion with its provider, while omitting the provider produced dependency_image_not_supplied. XB16-3 diagnostic baseline is verified; actual Xcode inputs and legacy binding coverage remain open. XB16-4 starts with a QuartzCore CALayer probe that creates parent and child layers, verifies superlayer identity, round-trips opacity and removes the child. It is an independent runtime observation, not a pixel-rendering or WSLg test. CI pending. XB17 remains the final stage.

### XB16-4 CoreGraphics bitmap probe

Added an SDK-free x86_64 probe for a 4x4 RGBA bitmap context, explicit 32-bit big-endian premultiplied-last format, opaque red fill, and verification of all 16 pixels. Linux and WSL2 reports are xb16-cg-bitmap.json. This is CPU bitmap rendering, not screen compositing or GPU acceleration. Both this and the QuartzCore probe await CI confirmation.

Run 52684218594 failed at link time with undefined _memset; runtime jobs were skipped. The bitmap array now uses explicit volatile byte initialization instead of aggregate zero initialization to avoid the implicit memset dependency. This is a targeted build fix, pending CI; no GUI runtime result is claimed.

Run 52684544568 confirmed XB16_QUARTZ_LAYER_OK and XB16_CG_BITMAP_OK on Linux and WSL2. All nine jobs except the guest compiler gate passed. Next probe checks whether the SwiftUI Text metadata accessor ($s7SwiftUI4TextVMa) is exported via dlsym. This is a candidate ABI symbol availability check only, not invocation, construction or rendering of SwiftUI Text. CI pending.

Run 52688049887 confirmed the Text accessor symbol on both hosts, exit 0 and empty stderr; nine jobs passed, guest compiler gate failed. A separate experimental swiftcall probe now invokes the accessor twice with complete metadata request 0, checks non-null stable metadata and complete response state. ABI declaration and runtime behavior await CI; this does not instantiate Text or render SwiftUI. Report xb16-swiftui-metadata.json.

Run 52689656054 confirmed metadata accessor execution on both hosts with exit 0 and empty stderr. Added an experimental x86_64 Swift value-witness layout check (size, stride, alignment and non-null witness entries) before constructing Text. ABI layout assumptions and runtime results await CI; no instance construction or rendering is claimed. Report xb16-swiftui-layout.json.

Run 52691043241 confirmed Text value-witness layout checks on Linux and WSL2. Added a declaration-only SwiftUI interface and compile-only Swift client using the generic StringProtocol Text initializer. The build records actual undefined symbols in xb16-swiftui-client-imports.txt. The declaration is experimental; no link or execution of this client is claimed until imports and runtime exports are checked. CI pending.

Run 52692673030 compiled the Text client and emitted _$s7SwiftUI4TextVyACxcSyRzlufC; nine jobs passed, guest compiler failed. Added independent runtime lookup of that exact initializer (without Mach-O underscore), report xb16-swiftui-init-symbol.json. This does not invoke the initializer; link and construction remain unverified.

Run 52694497657 confirmed initializer symbol lookup on both hosts. Added experimental Swift Text construction executable, compiler-generated ABI calls and declaration-only link stubs derived from undefined imports. The symbol assignment is provisional; linker and dyld must validate it. Report xb16-swiftui-text.json; CI pending, no rendering claimed.

Run 52696396683 linked the Text executable but both guests exited 139 with empty stdout/stderr. Added unbuffered C lifecycle markers before and after construction and after return from exercise, replacing buffered puts. Root cause remains unknown; CI pending. Existing guest compiler gate also failed.

Run 52698309884 failed at link with undefined _write because the project libSystem declaration omitted it. Added _write to tests/xb10/libSystem.tbd; no runtime implementation added. Runtime jobs were skipped, so the Text crash location remains unknown. Corrected CI pending.

Run 52698309884 failed linking the diagnostic C object: undefined _write. The existing project libSystem.tbd declares _write; explicitly pass it after the objects to test library selection/order. This is an attempted linker fix, not a confirmed root cause or Text crash fix. Runtime jobs were skipped. CI pending.

### XB16-5 startup-first track
Run 52700672728 reproduced the Text crash after TEXT_BEFORE_DESTROY on both hosts. Keep this XB16-4 issue open; prioritize actual Xcode startup blockers over exhaustive GUI coverage. Added local bundle preflight: PYTHONPATH=src python -m xcodebridge.app_preflight /path/to/Xcode.app --output preflight.json. It reads bundle metadata and discovers Mach-O candidates, reports static dependency evidence, does not execute the app or upload inputs. CI uses the project editor only, with two expected images. Actual Xcode bundle is not available in CI; runtime launch remains unverified. XB17 remains the final numbered stage.

XB16-5 local launch diagnostic: PYTHONPATH=src python -m xcodebridge.app_launch /path/to/Xcode.app --execute --timeout 30 --output launch.json. Run as an unprivileged user with Darling already installed. Captures exit code and stdout/stderr, distinguishes timeout and launcher errors, and never treats process exit as proof of GUI readiness. Timeout bounds the launcher wait, not necessarily all guest descendants. Mock tests cover outcomes; real Xcode execution is not tested. Previous run 52702843717 passed nine of ten jobs, guest compiler gate failed as before.

XB16-5: use the selected preinstalled Xcode on macos-15 GitHub Actions runner. The separate xb16-xcode-inventory workflow collects xcodebuild version, main executable and top-level bundled framework architectures and otool dependency metadata. Only JSON is uploaded; no Xcode binaries or SDKs are exported. Nested frameworks, symbols and Darling runtime comparison remain future work. First CI pending; runner version is recorded at execution rather than assumed.

Updated XB16-5 selection to macos-latest and numeric newest installed release-style Xcode. Candidate names and build identifiers filter common prerelease forms; this heuristic does not prove Apple release status or worldwide latest availability. DEVELOPER_DIR is shared by xcodebuild and inventory. CI records the actual selected version/build. No download or export of Xcode binaries. CI pending.

XB16-5 dependency comparison: python3 scripts/xb16_compare_xcode.py xcode-inventory.json --darling-root /opt/darling/libexec/darling --output comparison.json. Classifies direct absolute runtime paths and ranks dependencies by observed consumer count; relative paths require loader context. File presence is not ABI or symbol compatibility, and absent paths do not prove missing functionality. First real Xcode inventory run 52705337449 was queued at implementation time. Comparison not yet executed against actual inventory.

Actual inventory run 52705337449 selected Xcode 26.6 (17F113), inspected 297 images with zero reported errors, artifact 18223437250. Added dependent Linux comparison job downloading JSON metadata only, installing pinned Darling and reporting missing absolute paths ranked by consumer count. No runtime compatibility claim. New comparison job pending CI.

Run 52710230654 successfully inspected 297 Xcode images but comparison stopped because the installer also expected CLI/Foundation fixtures. Added explicit XCODEBRIDGE_INSTALL_ONLY=1 mode after archive verification, extraction and installed-path checks. Only the static comparison job opts in; existing runtime gates retain their original behavior. CI pending.

Run 52710999875 passed both inventory and comparison: 192 runtime paths present, 345 loader-context entries, 37 paths not found. libswiftSpatial has 87 consumers, libswiftQuickLookUI 12, RealityFoundation 7, CoreDevice and RealityKit 6 each. Artifact 18224023069. These are path counts, not launch blockers; otool -L can include dylib identity records. Added otool -l metadata collection for explicit load-command types and LC_RPATH to distinguish weak loads and identity records in future comparison. New collection not yet CI verified.

Run 52713262232 passed inventory and comparison after load-command collection. Comparison now consumes explicit load commands instead of otool -L where available, excludes LC_RPATH and dylib identity, reports unique strong consumers and direct strong entry loads separately. Architecture-specific load commands are not yet separated, and transitive launch reachability remains unverified. CI pending.

XB16-5 inventory now explicitly selects x86_64 with otool -arch x86_64, records non-x86_64 images separately, and fails if the main executable lacks that slice. This avoids conflating ARM64 dependencies with the Windows x86_64 target. Prior strong-load comparison run 52714303902 was queued; new CI not yet verified. XB17 remains the final stage; GUI installer is a proposed usability deliverable, not implemented.

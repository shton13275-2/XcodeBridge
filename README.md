# XcodeBridge

Research project exploring the feasibility of running genuine macOS development tools on Windows through compatibility layers.

> **Current status:** Research prototype. This project does not run Xcode or execute macOS binaries natively on Windows.

## CI efficiency policy

Workflow path filters, per-PR concurrency cancellation, and stage-specific validation are documented in docs/architecture/ci-efficiency.md.

## Current stage

- XB1: Darling architecture research — documented in the project history.
- XB2: Windows / WSL2 feasibility research — documented in the project history.
- XB3-A/B: Read-only Mach-O metadata parser with section and symbol-table inspection.
- XB3-C: Parser boundary hardening and LLVM comparison tooling.
- XB3-D: Static dependency inventory for explicitly supplied Mach-O files, with architecture-aware resolution, ambiguity reporting, FAT slice matching, and cycle detection.
- XB3-E: Adversarial parser validation.
- XB4: Windows host primitives and compatibility-model research. W1–W7 implemented; this does not establish AppKit compatibility.
- XB5: Swift runtime and API evidence probes. Findings are limited to the exact tested toolchains, signatures, and behavior.
- XB6: Bounded Xcode-style bundle inventory, Mach-O dependency analysis, bundle containment reporting, dyld path-token classification, and explicit evidence assessment. Synthetic fixtures only; no actual Xcode.app has been scanned.
- XB7-1: Windows native-loader boundary probe. Confirmed that Windows rejects the tiny Darwin Mach-O fixture with ERROR_BAD_EXE_FORMAT, while the Windows PE control executes.
- XB7-2: Darling Mach-O command-line runtime probe. CI builds an x86_64 Mach-O fixture, validates the Linux native-loader boundary, tests the harness, and executes the fixture using a digest-pinned official Darling package archive on Ubuntu.
- XB7-3: WSL2 host preflight diagnostics plus GitHub-hosted Windows 2025 jobs that boot Ubuntu under WSL2 and execute the pinned Darling Mach-O CLI probe inside that WSL2 guest. The runtime result is accepted only when the harness reports the expected success token and exit code.
- XB7-4 (initial): Darling developer-tool inventory and conditional Swift CLI compile/run probe. Missing tools are recorded as unavailable; only an observed Swift compiler compile and execution can count as a pass.
- XB7-4 first CI observation: the Mach-O fixture passes on Ubuntu and WSL2, but the discovered DarlingCLT `swiftc` shim cannot launch `/Library/Developer/DarlingCLT/usr/bin/swiftc`; no Swift compile/run success has been demonstrated. `xcodebuild` also reports that a full Xcode installation is required. See `docs/architecture/xb7-darling-toolchain-probe.md` and run [47233519177](https://github.com/actions/runs/47233519177).
- XB7-4 diagnostic correction: distinguish `swiftc_launch_failed` from a compiler-reported source/build failure, capture read-only details about the discovered compiler path and neighboring tools, and remove unsupported `xcrun` option probes. Re-run both Darling environments before interpreting the root cause; no Swift compile/run success is claimed yet.
- XB7-4 package investigation: CI #68 completed the expanded read-only scan of the pinned Darling archive in both Ubuntu and WSL2. `darling-cli` contains Mach-O command shims for `swift`, `swiftc`, and `xcrun` under `/usr/libexec/darling/usr/bin/`; the selected `DarlingCLT/usr/bin/swiftc` compiler target is absent. No `swift-driver` or `swift-frontend` payload was observed in the scanned CLI/runtime packages. The two `darling-cli-devenv-gui*` packages also contain no matching Swift tool entries. The Mach-O fixture passes, but Swift compilation remains unavailable; see `docs/architecture/xb7-darling-toolchain-probe.md`.
- XB7-5: independently probe the `clang` command shim, selected developer-directory target, and a minimal C compile/run fixture inside both Ubuntu-hosted Darling and WSL2-hosted Darling. CI run [#47254889565](https://github.com/actions/runs/47254889565) completed successfully across all six jobs. Both environments report `clang_toolchain_missing`: `/usr/bin/clang` is a Mach-O command shim, while `/Library/Developer/DarlingCLT/usr/bin/clang` is absent. The C compile/run was not reached; no Clang compilation success is claimed. The separate Python and Windows API workflows also passed: [#47254889700](https://github.com/actions/runs/47254889700) and [#47254889746](https://github.com/actions/runs/47254889746).
- XB7-6: read-only inventory of all 21 `.deb` packages in the pinned Darling release archive completed in Ubuntu and WSL2. CI run [#47256335791](https://github.com/actions/runs/47256335791) completed all six jobs successfully and uploaded the WSL2 inventory in the runtime observation artifact. The `darling-cli` package contains command shims for Clang, Swift, linker, and Xcode-related commands, but the selected Swift/Clang compiler targets are absent; no in-Darling source compilation or usable Apple SDK was demonstrated. See `docs/architecture/xb7-darling-toolchain-probe.md`.
- XB7-7 (host inventory): read-only inventory passed on Windows 2025 and Ubuntu 24.04 in CI [#47258943230](https://github.com/actions/runs/47258943230); both JSON artifacts were uploaded and the full Python suite passed. Windows runner: Clang/LLVM 20.1.8, MinGW GCC 15.2.0, GNU ld 2.46.0.20260210, and Windows Kits 10 directory roots; no Swift command on PATH. Ubuntu runner: Clang 18.1.3, GCC 13.3.0, Swift 6.4.3, all reporting Linux targets. No Apple SDK was identified. This is runner inventory only, not a report of the user's PC or proof of Darwin compilation. See `docs/architecture/xb7-host-toolchain-inventory.md`.
- XB7-7 host Darwin object generation: Windows 2025 Clang 20.1.8 and Ubuntu 24.04 Clang 18.1.3 emitted a minimal x86_64 Darwin Mach-O object for `x86_64-apple-macosx13.0` without an Apple SDK. CI [#47259502427](https://github.com/actions/runs/47259502427) verified Mach-O magic and CPU type in both outputs. This is compile-only evidence, not application linking or execution. See `docs/architecture/xb7-host-toolchain-inventory.md`.
- XB7-8: read-only linker command inventory plus a bounded attempt to link a minimal Darwin dylib without an Apple SDK or system libraries. Windows 2025 Clang 20.1.8 and Ubuntu 24.04 Clang 18.1.3 both produced verified x86_64 Mach-O `MH_DYLIB` outputs; CI [#47260677917](https://github.com/actions/runs/47260677917) passed all seven Python-workflow jobs and 116 tests. This does not test application/framework linking or execution. See `docs/architecture/xb7-darwin-link-probe.md`.
- XB7-9: bounded, read-only inventory of configured and conventional Apple SDK locations on Windows and Ubuntu. Neither tested runner exposed a structurally plausible macOS SDK candidate in the checked locations; CI [#47261656119](https://github.com/actions/runs/47261656119) passed nine jobs and 122 tests. SDK-dependent application/framework linking remains blocked on these tested runner images pending a compliant SDK environment. See `docs/architecture/xb7-apple-sdk-inventory.md`.
- XB7-10: independently probe the Foundation header and `-framework Foundation` link request on Windows and Ubuntu, without supplying or downloading an Apple SDK. Both runners report `foundation_header_not_found` and `foundation_framework_not_found`; CI [#47262187110](https://github.com/actions/runs/47262187110) passed all 11 jobs and 128 tests. The tested hosts can create Darwin Mach-O objects and a no-SDK dylib, but cannot compile against Foundation or resolve that framework without an SDK. See `docs/architecture/xb7-foundation-framework-boundary.md`.
- XB7-11: documented official Apple SDK distribution routes and published license constraints. The project does not have an identified authorized basis to install Apple SDKs on the existing Windows or Ubuntu runners; SDK-backed application/framework linking remains blocked there. No Apple SDK or developer tool was downloaded or installed. See `docs/architecture/xb7-apple-sdk-license-gate.md`.

## Next stage

- XB8-1: integrated two Win32 top-level windows, Cairo visible-HWND rendering, deterministic mouse-to-logical-child hit testing, focus transfer, and close/destroy lifecycle in one host executable. Windows CI [#47262935206](https://github.com/actions/runs/47262935206) passed and emitted `XB8_HOST_UI_INTEGRATION_OK`; Python CI [#47262948603](https://github.com/actions/runs/47262948603) passed all 11 jobs and 128 tests. This remains a Windows host integration test, not AppKit or CoreGraphics compatibility. See `docs/architecture/xb8-host-ui-integration.md`.

- XB8-2: connect a project-owned nested logical view tree to one Win32/Cairo host window. The same tree drives Cairo painting, pointer hit testing and ancestor bubbling, explicit Tab focus traversal, keyboard dispatch, and dirty-region propagation/repaint. Windows CI [#47267104915](https://github.com/actions/runs/47267104915) passed with both `XB8_HOST_UI_INTEGRATION_OK` and `XB8_LOGICAL_VIEW_TREE_HOST_OK`; the evidence artifact contains both logs. This is still a project-defined model, not AppKit compatibility. See `docs/architecture/xb8-logical-view-tree-host-integration.md`.
- XB8-3: add `WM_SIZE`-driven layout updates to the XB8 logical-tree host. The root tracks the Win32 client size, the panel keeps fixed insets, and the trailing button follows the panel's right edge. Windows CI [#47274496429](https://github.com/actions/runs/47274496429) passed both host probes and emitted `XB8_HOST_UI_INTEGRATION_OK` and `XB8_LOGICAL_VIEW_TREE_HOST_OK`; the evidence artifact includes both logs and resize pixel readback. This is a fixed-margin demo, not Auto Layout or AppKit compatibility; see `docs/architecture/xb8-logical-view-tree-host-integration.md`.
- XB8-4: constrain Cairo tree painting to the Win32 `PAINTSTRUCT.rcPaint` update rectangle. The probe writes a sentinel outside a small invalidated rectangle, checks the reported update bounds, verifies that the outside pixel is preserved, and confirms that the requested button region is repainted. CI [#47276250071](https://github.com/actions/runs/47276250071) passed the Win32/Cairo probe and the four companion workflows; the log verified the bounded update rectangle, preserved outside sentinel pixel (`0x030201`), and repainted button pixel (`0x50A028`). Evidence artifact: [xb8-integrated-win32-cairo-host-ui](https://github.com/actions/runs/47276250071/artifacts/15813047703). This is a bounded Win32/Cairo partial-redraw check, not a general compositor or AppKit/CoreGraphics compatibility; see `docs/architecture/xb8-logical-view-tree-host-integration.md`.

- XB8-5: add an independent Win32/Cairo probe for back-to-front sibling painting, reverse-order topmost hit testing, parent clipping of an overflowing child, and partial redraw that preserves z-order. Windows/Cairo CI [#47280423986](https://github.com/actions/runs/47280423986) and [#47280440131](https://github.com/actions/runs/47280440131) passed, including the `XB8_Z_ORDER_PARENT_CLIP_OK` marker and pixel readback for overlap, parent clipping, and outside-update preservation. Evidence artifacts: [15814979845](https://github.com/actions/runs/47280423986/artifacts/15814979845) and [15816225001](https://github.com/actions/runs/47280440131/artifacts/15816225001). This is a bounded Win32/Cairo test, not AppKit/Core Animation/CoreGraphics or Xcode compatibility. See `docs/architecture/xb8-z-order-parent-clipping.md`.

- XB8-6: add a Win32/Cairo probe for child visibility toggles, detach/reattach, movement, old/new region invalidation, hit-test consistency, and preservation of an outside sentinel. Windows/Cairo CI [#47283170593](https://github.com/actions/runs/47283170593) passed and emitted `XB8_VIEW_LIFECYCLE_INVALIDATION_OK`; pixel readback confirmed child visibility, detach/reattach, movement, and preservation of the outside sentinel (`0x030201`). Evidence artifact: [xb8-integrated-win32-cairo-host-ui](https://github.com/actions/runs/47283170593/artifacts/15816414469). This is a bounded Win32/Cairo test, not AppKit/Core Animation/CoreGraphics or Xcode compatibility. See `docs/architecture/xb8-view-lifecycle-invalidation.md`.

- XB8-7: add a standalone C probe for host-held keyboard-focus and pointer-capture references. Hiding a target or ancestor, or detaching a target or ancestor, clears references into that subtree; hidden/detached nodes cannot receive stale input or reacquire focus/capture; reattachment restores tree membership only. Windows/Cairo CI [#47335805840](https://github.com/actions/runs/47335805840) completed successfully. The job compiled and ran the new probe with GCC C11, `-Wall -Wextra -Werror`, and emitted `XB8_FOCUS_CAPTURE_LIFECYCLE_OK`; all six host integration probes in the job passed. The four companion workflows also completed successfully: [Darling WSL2 #47335805805](https://github.com/actions/runs/47335805805), [Windows API #47335805878](https://github.com/actions/runs/47335805878), [Python tests #47335805817](https://github.com/actions/runs/47335805817), and [Darwin Mach-O #47335805873](https://github.com/actions/runs/47335805873). Evidence artifact: [xb8-integrated-win32-cairo-host-ui](https://github.com/actions/runs/47335805840/artifacts/15842365336) (76,645 bytes; expires 2026-12-18). This is a project-owned logical state model, not the Win32 OS pointer-capture API, actual keyboard-focus message handling, AppKit/NSView responder-chain behavior, or Xcode compatibility. See `docs/architecture/xb8-focus-capture-lifecycle.md`.

## XB9 research direction

- XB9-1: audit existing AppKit-inspired and Objective-C runtime tests against Apple's public AppKit, NSResponder, NSView, Objective-C runtime, and Foundation documentation. The assessment records that earlier XB4/XB8 tests validate project-owned models and Windows host primitives, not Apple's AppKit or Apple Objective-C runtime ABI. It recommends pausing further model-only UI expansion and prioritizing a documented runtime-candidate ABI inventory (XB9-2) and AppKit contract inventory (XB9-3). See `docs/architecture/xb9-appkit-objc-compatibility-gap.md`.

## XB9 runtime research

- XB9-2: inventory the GNUstep/libobjc2 Objective-C runtime candidate documented for Windows. The toolchain selects the `gnustep-2.0` ABI; libobjc2 documents API overlap with Apple's Objective-C Runtime Reference, while Apple documents its macOS runtime as a Mac-specific implementation. API overlap does not establish Apple ABI identity. The existing XB4 Objective-C smoke test does not identify the runtime vendor or verify Apple ABI metadata/layout. See `docs/architecture/xb9-objective-c-runtime-candidate-inventory.md`.

## XB9 AppKit contract inventory

- XB9-3: compare Apple's public NSApplication/NSWindow/NSView/NSResponder/NSEvent/text-input/menu contracts with the GNUstep GUI source tree. Core class implementation files and corresponding test areas exist in GNUstep, but source/test presence does not prove Apple behavioral, ABI, rendering, or OS-service compatibility. The upstream GNUstep API-gap audit (dated 2026-07-21, revision gui-0_32_0, compared against Xcode 26.3 AppKit headers) reports substantial modern API gaps including TextKit 2, diffable data sources, file promises, window tabs, haptics and macOS 26 UI APIs. GNUstep's Windows toolchain describes optional GUI/AppKit support as experimental. See `docs/architecture/xb9-appkit-contract-inventory.md`.

## Explicit non-claims

No AppKit implementation, Apple Objective-C ABI compatibility, Apple Foundation/CoreFoundation binary compatibility, CoreGraphics API/ABI compatibility, Darwin service compatibility, full dyld compatibility, Xcode IDE launch, or complete Xcode build workflow has been demonstrated. The host-independent view and event models are project-defined models, not reproductions of AppKit semantics.


## XB9-3a: GNUstep headless GUI test feasibility

- XB9-3a confirms that GNUstep upstream currently runs its GUI test suite on Ubuntu 24.04 using the Cairo backend, Xvfb, `gdnc`, and `xvfb-run -a make check`. The normal Linux jobs are not equivalent: upstream explicitly builds `libs-back` for the headless GUI job because that backend is needed to run GUI tests rather than skip them. This establishes a feasible Linux test route, not XcodeBridge test results or Apple AppKit compatibility. The next stage is an isolated, pinned upstream-baseline workflow with logs and explicit failure handling. See `docs/architecture/xb9-gnustep-headless-test-feasibility.md`.


## XB9-3b: Pinned GNUstep headless GUI baseline workflow

- Added `.github/workflows/xb9-gnustep-headless.yml`, an isolated Ubuntu 24.04 workflow that follows the GNUstep upstream Cairo/Xvfb test path. It pins the GNUstep GUI source and its source dependencies by commit SHA, verifies each checkout, builds the GNUstep 2.2 runtime stack, and runs `xvfb-run -a make check`.
- The workflow captures installed apt package versions and build/test logs, with a 90-minute timeout. The runner's Ubuntu image and apt repository are not immutable, so this is source-pinned rather than fully hermetic.
- First CI run [#47464084880](https://github.com/actions/runs/47464084880) exposed a shell issue when sourcing GNUstep's `GNUstep.sh`; it was corrected by disabling Bash `nounset` only in the affected steps and fixing summary output. Follow-up run [#47465123463](https://github.com/actions/runs/47465123463) completed all build stages and the upstream GUI suite: **4,940 passed, 6 skipped sets, 0 failed**. The test output ended with `All OK!`. The skipped sets include features unavailable in the selected Linux build (the log notes OpenGL pixel-format and PDF-rendering limitations). This validates the pinned GNUstep/Linux Cairo/Xvfb baseline only; it does not establish Apple AppKit, Apple ABI, macOS WindowServer, or Xcode compatibility. Logs: [artifact 15908769947](https://github.com/actions/runs/47465123463/artifacts/15908769947). See `docs/architecture/xb9-gnustep-headless-test-feasibility.md`.


## XB9-4: GNUstep responder-chain contract probe

- Added a project-owned Objective-C probe for the documented `NSResponder` responder-chain action contract: next-responder links, forwarding to the first handler, sender preservation, and the no-handler result after detaching the target. It compiles and runs against the pinned GNUstep build in the headless CI job and emits `XB9_GNUSTEP_RESPONDER_CHAIN_CONTRACT_OK`. This checks a narrow GNUstep behavior against Apple's published API contract; it does not run Apple AppKit or establish broad AppKit, ABI, macOS, or Xcode compatibility. See `docs/architecture/xb9-responder-chain-contract.md`.


## XB9-5: Automatic NSView hierarchy responder-chain probe

- Added a GNUstep/Linux executable that creates a deferred NSWindow, installs nested NSViews, and checks automatic next-responder links, window reachability, and detach/reattach behavior. The test runs under Xvfb in the pinned GNUstep headless workflow and emits `XB9_GNUSTEP_VIEW_HIERARCHY_RESPONDER_CHAIN_OK`. PR CI on commit `24382a7b8c19c35ee3708c775b17d2054d4aeeed` passed: the new probe, the existing responder-chain probe, and the upstream GUI suite (4,940 passed, 6 skipped sets, `All OK!`). The Darling/WSL2 regression workflow and companion Windows, Python, and Darwin checks also completed successfully. This is a GNUstep implementation check only; it does not execute Apple AppKit or establish Apple ABI, macOS services, or Xcode compatibility. Evidence: [GNUstep PR run #39](https://github.com/actions/runs/47526215143) and [Darling/WSL2 run](https://github.com/actions/runs/47526215092). See `docs/architecture/xb9-view-hierarchy-responder-chain.md`.


## XB9-6: NSWindow first-responder transition probe

- Added a GNUstep/Linux probe for `NSWindow -makeFirstResponder:` using two attached test views with controllable `becomeFirstResponder` and `resignFirstResponder` results. It checks refusal to resign, fallback to the window when the proposed responder refuses promotion, successful promotion, and the nil-to-window transition. The Apple public contract and pinned GNUstep implementation inspection are documented. The test runs under Xvfb and emits `XB9_GNUSTEP_WINDOW_FIRST_RESPONDER_TRANSITIONS_OK`. CI run [#47526917042](https://github.com/actions/runs/47526917042) passed: the new probe, both preceding XcodeBridge responder-chain probes, and the pinned upstream GNUstep GUI suite. The companion Python, Win32/Cairo, Windows API, Darwin Mach-O, and Darling/WSL2 workflows also completed successfully. Evidence artifact: [15935936347](https://github.com/actions/runs/47526917042/artifacts/15935936347). This is a narrow GNUstep observation, not Apple AppKit execution or Xcode-on-Windows evidence. See `docs/architecture/xb9-window-first-responder-transitions.md`.



## XB9-7: NSView key-view loop navigation probe

- Added a GNUstep/Linux probe for explicit `NSView` key-view loop links and `NSWindow` forward/backward key-view selection. It verifies reciprocal previous/next links, ordinary traversal, and skipping a view whose `acceptsFirstResponder` returns false. The probe runs under Xvfb in the pinned GNUstep headless workflow and emits `XB9_GNUSTEP_KEY_VIEW_LOOP_NAVIGATION_OK`. GNUstep CI [#47527619348](https://github.com/actions/runs/47527619348) passed the new probe with `XB9_GNUSTEP_KEY_VIEW_LOOP_NAVIGATION_OK`; the upstream GUI suite also completed with **4,940 passed, 6 skipped sets, 0 failed**, ending in `All OK!`. Companion Win32/Cairo [#47527619230](https://github.com/actions/runs/47527619230), Windows API [#47527619219](https://github.com/actions/runs/47527619219), Darling/WSL2 [#47527619263](https://github.com/actions/runs/47527619263), Darwin Mach-O [#47527619257](https://github.com/actions/runs/47527619257), and Python [#47527619232](https://github.com/actions/runs/47527619232) workflows also completed successfully. GNUstep logs artifact: [15936061550](https://github.com/actions/runs/47527619348/artifacts/15936061550). This checks programmatic GNUstep navigation only; it does not synthesize Tab/Shift-Tab events, activate a key window, execute Apple AppKit, or demonstrate Xcode on Windows. See `docs/architecture/xb9-key-view-loop-navigation.md`.


## XB9-8: Synthetic keyboard event dispatch probe

- Added a GNUstep/Linux probe that constructs synthetic Tab and Shift-Tab NSEvent objects and sends them through NSApplication -sendEvent:. It verifies delivery to the current first responder and forward/backward key-view movement while the test window is visible but remains non-key.
- PR #53 CI on commit `0fdec9477f114f47ff90ae6c6febd547072354f1` passed. The new probe emitted `XB9_GNUSTEP_KEYBOARD_EVENT_DISPATCH_OK`; the pinned upstream GNUstep GUI suite reported **4,940 passed, 6 skipped sets, 0 failed**, ending with `All OK!`. GNUstep PR run: [#47528832319](https://github.com/actions/runs/47528832319). Logs artifact: [15936088222](https://github.com/actions/runs/47528832319/artifacts/15936088222).
- Companion Python, Win32/Cairo, Windows API, and Darwin Mach-O workflows passed. Darling/WSL2 run [#47528832294](https://github.com/actions/runs/47528832294) completed with the WSL2 Darling execution job cancelled during package/runtime setup; WSL2 boot, fixture build, Linux Darling execution, and other jobs passed. This run does not prove Darling execution inside WSL2. The partial-run logs artifact is [15935964835](https://github.com/actions/runs/47528832294/artifacts/15935964835).
- This is synthetic GNUstep/Linux evidence only. It does not test physical keyboard input, real window-server input capture, Full Keyboard Access settings, accessibility, Apple AppKit, Apple API/ABI equivalence, or Xcode on Windows. See `docs/architecture/xb9-keyboard-event-dispatch.md`.


## XB9-9: Batched keyboard and pointer event routing

- Added one GNUstep/Linux probe that sends a synthetic Command-modified key-down and Control-modified left mouse-down through `NSApplication -sendEvent:`. The test uses a titled window because the pinned GNUstep `NSWindow -canBecomeKeyWindow` implementation rejects borderless windows by default; it asserts key eligibility and key-window state before event dispatch.
- The pinned GNUstep `NSWindow -sendEvent:` implementation only delivers an initial left click to the hit-tested view when the window was already key or the view accepts the first mouse. The probe establishes the key-window precondition before checking mouse delivery and modifier preservation.
- Previous retries [#47531469526](https://github.com/actions/runs/47531469526) and [#47531475680](https://github.com/actions/runs/47531475680) failed because the borderless test window could not become key. The corrected titled-window probe passed in CI [#47600853853](https://github.com/actions/runs/47600853853) and emitted `XB9_GNUSTEP_INPUT_EVENT_ROUTING_BATCH_OK`; the upstream GUI suite reported 4,940 passed, 6 skipped sets, and 0 failed. Logs: [artifact 15967346611](https://github.com/actions/runs/47600853853/artifacts/15967346611).
- This is synthetic GNUstep/Linux evidence only. It does not establish physical input, native Windows event integration, Apple AppKit equivalence, text input method behavior, or Xcode-on-Windows execution. See `docs/architecture/xb9-input-event-routing-batch.md`.


## XB9-10: Objective-C runtime reflection contract probe

- Added a GNUstep/libobjc2 probe based on Apple's public Objective-C Runtime API contracts. It checks class registration/name/superclass, metaclass discovery, inherited method lookup, local method enumeration, method selector/argument/type metadata, inherited class-method lookup, instance-variable metadata/offset/instance size, and actual message dispatch.
- The test is integrated into the pinned GNUstep headless workflow with warnings treated as errors. CI run [#47603850317](https://github.com/actions/runs/47603850317) completed successfully and emitted `XB9_GNUSTEP_RUNTIME_REFLECTION_CONTRACT_OK`; the upstream GUI suite reported **4,940 passed, 6 skipped sets, 0 failed**. Logs: [artifact 15968148720](https://github.com/actions/runs/47603850317/artifacts/15968148720).
- This is a GNUstep runtime observation, not a comparison against a live Apple runtime. It does not establish Apple's Objective-C ABI, private metadata layout, Apple framework compatibility, or Xcode-on-Windows execution. No Apple SDK, Xcode, or Apple framework binary is downloaded or used. See `docs/architecture/xb9-runtime-reflection-contract.md`.


## XB9-11: Apple Objective-C Runtime and GNUstep/libobjc2 contract comparison

- Added a source-level comparison of Apple's published macOS Objective-C Runtime contract against GNUstep/libobjc2 at pinned source revision `d0b8a0401d030a23e1ca1218290b83b9ba892ed6`, plus Apple's open-source objc4-951.1 public `objc.h` at pinned revision `fb265098298302243cd7eeaa1f63f0ba7786dd9a`.
- Confirmed distinctions requiring explicit attention: GNUstep runtime ABI selection and its `objc_msg_lookup_sender` path, Apple's documented `objc_msgSend` family, optional runtime capabilities that must be queried at runtime, and the default Windows `BOOL` typedef difference (`int` versus Apple's macOS `signed char` path).
- This is source/documentation evidence, not a live Apple-runtime comparison. It does not prove an Apple binary can run against libobjc2, nor AppKit/Foundation compatibility or Xcode launch on Windows. No Apple SDK, Xcode package, or Apple framework binary was downloaded or used. See `docs/architecture/xb9-apple-runtime-contract-diff.md`.


## XB9-12: Windows Objective-C runtime identity and capability report

- Added a Windows CI report for the actual pinned GNUstep MSVC candidate: Clang target/ABI/flags, Objective-C runtime DLL identity and exports, `objc.lib` symbols, runtime capability queries, Windows `BOOL` representation, and generated assembly for normal and superclass message sends.
- This stage measures GNUstep on Windows only. It does not execute or compare Apple's runtime, prove Apple ABI compatibility, or demonstrate Apple-built Mach-O loading or Xcode launch. Validation remains pending until the Windows job emits `XB9_12_WINDOWS_OBJC_RUNTIME_REPORT_OK` and uploads its evidence. See `docs/architecture/xb9-12-windows-objc-runtime-report.md`.

- XB9-12 Windows CI passed in run [#47606791741](https://github.com/actions/runs/47606791741), job `145947134481`. The report emitted `XB9_12_WINDOWS_OBJC_RUNTIME_REPORT_OK`, verified the Objective-C metadata anchor dispatch returned 42, recorded `BOOL` as signed 4-byte `int` (`encoding=i`) under the default Windows configuration, and reported all six queried libobjc2 capabilities as supported. The assembly-only output step also completed and the evidence artifact was uploaded: [15968923116](https://github.com/actions/runs/47606791741/artifacts/15968923116). This is GNUstep/libobjc2 evidence only, not Apple ABI parity. See `docs/architecture/xb9-12-windows-objc-runtime-report.md` and [PR #57](https://github.com/shton13275-2/XcodeBridge/pull/57).

## XB9-13: Windows Mach-O runtime compatibility gap map

- Compared XcodeBridge's current static Mach-O inspection, Windows native-loader boundary, GNUstep/Swift probes, and Win32/Cairo models against pinned Wintosh, Darling, and Morpheus source snapshots.
- Wintosh is the closest Windows architecture reference; Morpheus contributes loader/fixup/ABI design references; Darling contributes the separation of Mach-O loading, Darwin services, and frameworks.
- The gap map identifies Windows guest-image mapping and a no-import Mach-O entry test as the next missing end-to-end loader capability. It does not claim that any reference project runs Xcode on Windows.
- No third-party source was copied. Wintosh's original MIT notice is not a blanket license for its mixed-provenance tree; Darling-derived GPL and other component notices require file-level review. See `docs/architecture/xb9-13-windows-macho-runtime-gap-map.md`.

## XB9-14: Windows Mach-O entry feasibility spike

- Added a test-only Windows loader for a strict synthetic x86_64 Mach-O subset: one read/execute `__TEXT` segment, one `LC_MAIN`, and no imports or relocations.
- The positive fixture contains only `mov eax, 42; ret`; negative fixtures test wrong architecture and an out-of-range entry. Both negative cases were rejected before memory allocation.
- The Windows probe validated command/range bounds, mapped memory read/write, changed it to read/execute, flushed the instruction cache, and invoked the fixed zero-argument entry. It returned `42`.
- Latest Windows CI [#47607838229](https://github.com/actions/runs/47607838229) passed with `XB9_14_WINDOWS_MACHO_ENTRY_OK` and uploaded [artifact #15970031479](https://github.com/actions/runs/47607838229/artifacts/15970031479). The Python suite [#47607838219](https://github.com/actions/runs/47607838219) passed all 132 tests.
- This does not implement general dyld, ABI, framework, or Xcode compatibility. No Apple SDK or third-party source is used. See `docs/architecture/xb9-14-windows-macho-entry.md`.

### XB9-14 first Windows attempt

- The valid synthetic Mach-O image was mapped and entered successfully; it returned `42`.
- The out-of-range entry fixture was rejected before allocation.
- The wrong-architecture fixture was also rejected before allocation, but was classified as generic `invalid_macho` because the CPU subtype check ran before architecture classification. The check order has been corrected; the fresh run is pending.

### XB9-14 Python test follow-up

- The fixed-width `__TEXT` name assertion was corrected to strip a null byte. The complete Python suite subsequently passed on the XB9-15 head in run [#47609852266](https://github.com/actions/runs/47609852266): **138 tests passed**.


## XB9-15: Windows Mach-O in-image pointer rebase

- Added a bounded synthetic x86_64 Mach-O fixture with three segments (`__TEXT`, `__DATA`, `__LINKEDIT`), `LC_DYLD_INFO_ONLY`, and exactly one classic `REBASE_TYPE_POINTER` fixup.
- The Windows probe validates the single rebase opcode sequence and ULEB128 bounds before allocation, adjusts an in-image pointer to the actual mapping address, verifies the pointer, and executes the fixed synthetic entry (expected return value `42`).
- Negative fixtures cover an out-of-range `__DATA` rebase offset and a truncated ULEB128 value; both must be rejected before allocation.
- This is a test-only subset, not general dyld, chained-fixup, binding, dylib, Darwin runtime, framework, or Xcode support. No Apple SDK, Xcode package, Apple framework binary, private header, or third-party source is used. See `docs/architecture/xb9-15-windows-macho-rebase.md`.
- Verified on the latest code head in Windows workflow [#47609852251](https://github.com/actions/runs/47609852251), job `145956787543`: valid fixture returned `42`, the rebased pointer matched the actual mapped entry address, and both malformed fixtures were rejected before allocation. The workflow emitted `XB9_15_WINDOWS_MACHO_REBASE_OK` and uploaded [artifact #15970578667](https://github.com/actions/runs/47609852251/artifacts/15970578667). The full Python test job in run [#47609852266](https://github.com/actions/runs/47609852266) passed all **138 tests**.


## XB9-16: Windows Mach-O multiple in-image pointer rebases

- The next stage is scoped to multiple synthetic in-image pointer fixups, including consecutive and non-consecutive locations, strict stream bounds, pointer-target validation, and rejection before allocation for malformed data.
- Apple dyld's public source confirms the relevant immediate-count and ULEB-count opcode processing and pointer-size advancement. See `docs/architecture/xb9-16-windows-macho-multi-rebase.md`.
- Implemented and verified a bounded synthetic probe for three in-image pointer fixups. Windows workflow [#47730416737](https://github.com/actions/runs/47730416737) passed on head `5963df22277cbb9b7d83ec145d0cfee6183ccee0`: the two controlled entries returned `42` and `43`, all three rebases were verified, and three malformed fixtures were rejected before allocation. The run emitted `XB9_16_WINDOWS_MACHO_MULTI_REBASE_OK` and uploaded [evidence artifact #16020539094](https://github.com/actions/runs/47730416737/artifacts/16020539094). The repository-wide Python workflow [#47730416827](https://github.com/actions/runs/47730416827) also passed. This remains a synthetic subset, not general Mach-O or Xcode compatibility.


## XB9-17: Shared Windows Mach-O loader core

- Introduced a reusable, Windows-only experimental loader module under `runtime/windows/` rather than keeping mapping and rebasing logic only in isolated probes.
- The bounded subset validates x86_64 `MH_EXECUTE`, page-aligned non-overlapping segments, `LC_MAIN`, and a small classic pointer-rebase opcode set before guest allocation. It applies rebases, sets no-access gaps and segment protections, and exposes image unload/address helpers.
- The Windows integration probe reuses the XB9-16 synthetic fixtures: the two controlled entries must return `42` and `43`; malformed offset, truncated ULEB, and non-executable target fixtures must be rejected before guest allocation.
- This remains a test-only experimental foundation. It does not implement symbol binding, dylib loading, Darwin startup/runtime, frameworks, or Xcode. See `docs/architecture/xb9-17-windows-macho-loader-core.md`.
- Windows CI passed on commit `83089a44201752541ecdfdac4ea7fbd51f63a178` in run [#47736100055](https://github.com/actions/runs/47736100055): MSVC `/W4 /WX` compilation succeeded, the valid image returned **42** and **43**, and all three malformed fixtures were rejected before guest allocation. The workflow emitted `XB9_17_WINDOWS_MACHO_LOADER_CORE_OK` and uploaded [evidence artifact #16024085524](https://github.com/actions/runs/47736100055/artifacts/16024085524).

## XB9-57: Bounded Windows MH_DYLIB image mapping

- Added a separate Windows mapping API for a strict x86_64 MH_DYLIB subset: one LC_ID_DYLIB, sectionless LC_SEGMENT_64 commands, non-overlapping page-aligned VM/file ranges, a readable executable __TEXT segment, no writable-executable mappings, and a 64 MiB bound.
- The mapper copies file-backed segments into a zero-initialized reservation, leaves VM gaps PAGE_NOACCESS, applies per-segment initial protections, and translates preferred VM addresses only when they land inside a mapped segment.
- The allowlist deliberately rejects dependency commands, classic or chained fixup metadata, export/symbol tables, initializers, and all other unsupported load commands before allocation. This is a mapping primitive only; it does not bind or execute a dylib. See docs/architecture/xb9-57-bounded-dylib-image-mapping.md.


## XB9-58: Read-only dylib validation plans and tracked unmapping

- Added a read-only validation API that produces a bounded MH_DYLIB mapping plan without reserving guest memory. A separate map API revalidates the supplied bytes and compares the complete plan before allocation, preventing a modified or stale plan from bypassing parser checks.
- Kept the existing validate-and-map API as a convenience wrapper.
- Changed dylib unmapping to report whether VirtualFree actually released the reservation. When release fails, the mapped-image structure is preserved; if cleanup fails during mapping setup, the API returns CLEANUP_FAILED and leaves the outstanding allocation visible to the caller.
- Windows fixtures cover plan metadata, malformed-input rejection with cleared plan output, tampered-plan rejection before allocation, map-from-plan behavior, and idempotent release of an already-cleared image. No OS-level VirtualFree failure is artificially claimed or simulated.
- The accepted image subset is unchanged: no dependency loading, rebasing, symbol resolution, binding, initializers, or code execution. See docs/architecture/xb9-58-dylib-validation-plan.md.

## XB9-59: Partial mapping ownership and transaction rollback

- Extended the runtime map callback contract with explicit COMPLETE, NO_RESOURCE, and PARTIAL outcomes. A failed callback that returns a non-null resource handle is conservatively treated as a partial mapping and included in rollback.
- The transaction now releases the failed image's partial resource first, then earlier dependency mappings in reverse acquisition order. Rollback continues after an individual release failure.
- Added per-image partial-mapping state and a partial-map count. If release fails, the outstanding handle remains in the result with its partial ownership state, so a caller can diagnose and retry cleanup.
- Windows transaction fixtures exercise both successful cleanup of a partially acquired mapping and a rollback failure that retains the failed image's handle. The existing no-resource map failure and ordinary bind rollback cases remain covered.
- This stage changes the transaction ownership contract but does not yet connect the `MH_DYLIB` mapper adapter. It does not add dependency mapping, dyld fixups, symbol resolution, import binding, initializers, or real-Xcode loading. See docs/architecture/xb9-59-partial-map-rollback.md.

## XB9-60: Bounded MH_DYLIB runtime transaction adapter

- Added a Windows adapter that binds the strict `MH_DYLIB` mapping primitive to the generic dependency-ordered runtime transaction callbacks.
- Each caller-owned image context retains immutable file bytes, a prevalidated mapping plan, and the mapped-image handle. The transaction validation callback reparses every file and compares its plan before the first image is mapped.
- The map callback transfers complete mappings normally and can transfer a retained mapper allocation as a PARTIAL handle if mapper cleanup failed. The existing transaction then owns rollback. The bind callback is deliberately a checked no-op because the currently accepted load-command subset contains no imports or fixups.
- Windows CI now builds and runs a two-image adapter fixture, verifies both images reach BOUND through the transaction, checks mapped bytes, and confirms that a modified second image is rejected during preflight before either image is allocated.
- This connects only independent, no-dependency/no-fixup synthetic dylibs. It does not load a dependency-bearing framework, perform symbol resolution or dyld fixups, run initializers, or establish Xcode-on-Windows compatibility. See docs/architecture/xb9-60-dylib-runtime-adapter.md.

## XB9-61: Real Mach-O runtime file inventory

- Added a file-backed inventory adapter that reads caller-selected thin/FAT Mach-O files through the existing architecture-aware reader, extracts exactly one LC_ID_DYLIB identity plus dependency and LC_RPATH metadata, and constructs a dependency-first graph from the explicitly supplied file set.
- The inventory rejects missing dependencies, duplicate image IDs, repeated dependency names, and dependency cycles. Results are staged and leave the caller's prior inventory unchanged on failure; diagnostics preserve the underlying reader, dependency, or graph status.
- Windows MSVC /W4 /WX fixtures write synthetic Mach-O load-command files to disk and exercise the complete file-reader-to-inventory path, including a three-image order, runpath retention, missing/duplicate/cycle failures, and ARM64 slice selection.
- These are synthetic on-disk command-table fixtures, not authentic Apple framework binaries. This stage does not recursively discover bundle contents, resolve @rpath candidates to files, map these file records through the runtime adapter, apply fixups, resolve symbols, run initializers, or establish Xcode-on-Windows compatibility. See docs/architecture/xb9-61-real-macho-runtime-inventory.md.

## XB9-62: Recursive Mach-O dependency file discovery

- Added a bounded closure-discovery API that reads one explicit root image and recursively scans newly discovered dependencies using the existing Mach-O file reader, ordered LC_RPATH candidate planner, POSIX-to-Windows namespace translator, and host file probe.
- Dependency paths are normalized before translation. Dot segments are collapsed; paths escaping the POSIX root are rejected before probing. Candidate search order is retained, and probe errors are not treated as missing files.
- Required load/re-export/upward dependencies must resolve. Missing weak dependencies are recorded as optional; lazy-load dependencies are retained as deferred. The graph planner validates image identities, cycles, and dependency-first order.
- Windows MSVC /W4 /WX fixtures exercise a three-image transitive closure, @executable_path and @loader_path expansion, weak/lazy handling, missing required dependency rejection, cycle rejection, and path traversal rejection.
- These remain synthetic on-disk load-command fixtures. This stage discovers files but does not map dependency-bearing framework images, apply dyld fixups, resolve symbols, initialize Apple runtimes, or establish Xcode-on-Windows compatibility. See docs/architecture/xb9-62-recursive-macho-dependency-discovery.md.

## XB9-63: Dependency-aware MH_DYLIB mapping transaction

- Extended the strict Windows MH_DYLIB mapper to validate bounded LC_LOAD_DYLIB, weak-load, re-export, lazy-load, upward-load, and LC_RPATH declarations. Binding, rebase, chained-fixup, export, symbol, initializer, and unknown commands remain rejected.
- Added an architecture-selecting file-slice reader with explicit ownership/release semantics.
- Added a discovery-to-mapping bridge that excludes the root executable, verifies each on-disk dependency's ID/dependency-command sequence/RPATH/slice size against the discovery snapshot, prepares every mapper plan before allocating, and remaps dependency edges into the dylib-only transaction.
- The existing runtime transaction maps dependencies before dependents, invokes only the checked no-op bind callback for the strict no-fixup subset, and retains unreleased handles when rollback cannot finish. Total slice memory is capped at 256 MiB; each image retains the mapper's 64 MiB limits.
- Windows MSVC /W4 /WX fixtures cover a three-image executable/Widget/Core layout, dependency-first mapping, mapped segment contents, stale dependency metadata rejection, and chained-fixup rejection before any mapping.
- These are synthetic Mach-O files. The root executable is not mapped here, and the implementation does not resolve symbols, apply fixups, run initializers, initialize Apple runtimes, or establish Xcode-on-Windows compatibility. See docs/architecture/xb9-63-dependency-aware-dylib-mapping.md.

## XB9-64: Classic cross-dylib symbol binding

- The Windows `MH_DYLIB` mapper now recognizes bounded `LC_SYMTAB` and `LC_DYLD_INFO[_ONLY]` metadata only when the dyld-info record contains the regular classic bind stream and no rebase, weak-bind, lazy-bind, or export-trie operations.
- The runtime transaction now supplies the discovered image/dependency map to its bind callback. Positive dependency ordinals are resolved against the exact discovered dependency entry, not a global symbol search.
- Export lookup reads bounded 64-bit `nlist` records and accepts only externally visible `N_SECT` definitions whose VM addresses land inside a mapped segment. Each regular bind stream is parsed into bounded intents; all symbol targets are resolved before a staged pointer-write batch is applied.
- Bind writes temporarily change mapped segments to writable, non-executable protection, apply the validated batch, restore the original protections, and flush the instruction cache. A missing strong import or unsupported bind stream fails the runtime transaction and triggers its existing rollback path.
- Windows MSVC /W4 /WX integration fixtures create a synthetic Widget→Core dependency, export `_core_entry` from Core, bind a Widget data slot to the mapped Core address, and verify that the written pointer equals the actual mapped symbol address. A missing-export fixture verifies bind failure and transaction rollback.
- These remain synthetic x86_64 Mach-O fixtures. Weak/lazy binding, special ordinals, rebase, export tries, chained fixups, root executable binding, real Apple frameworks, Objective-C/Swift initialization, AppKit, and Xcode startup are not implemented. See docs/architecture/xb9-64-classic-dylib-binding.md.
## XB9-65: Bounded Export Trie symbol resolution

- Added a bounded Export Trie lookup that can read exports from either LC_DYLD_INFO[_ONLY] export offsets or LC_DYLD_EXPORTS_TRIE. It caps trie payloads at 4 MiB and validates node/edge offsets, ULEB encodings, exact name paths, terminal extents, and cyclic traversal.
- The classic binder now falls back to the selected dependency's Export Trie when no matching LC_SYMTAB external N_SECT entry exists. Regular, non-absolute terminals are translated from image-relative offsets through the mapped image and must land inside a segment.
- Re-export, absolute, weak-definition, and stub/resolver terminals remain unsupported. Linkedit symbol/string/bind/export ranges are checked for overlap before binding.
- Windows MSVC /W4 /WX tests cover valid/missing exports, malformed and cyclic trie nodes, unsupported terminal kinds, plus an end-to-end synthetic Widget→Core bind where Core exports only through LC_DYLD_EXPORTS_TRIE.
- These are synthetic x86_64 Mach-O fixtures. Rebase, weak/lazy binding, chained fixups, real Apple frameworks, Objective-C/Swift initialization, AppKit, and Xcode startup remain unsupported. See docs/architecture/xb9-65-export-trie-resolution.md.
## XB9-66: Classic pointer rebase integration for MH_DYLIB

- Added a bounded classic 64-bit pointer-rebase parser with ULEB bounds, segment file/VM range checks, duplicate destination rejection, and support for common pointer rebase opcodes.
- The strict MH_DYLIB mapper now preflights the rebase payload from LC_DYLD_INFO[_ONLY], verifies that its original pointer targets land within a mapped segment, and retains validated rebase metadata in mapping plan version 2.
- The runtime transaction stages every rebased destination and actual Windows target address, temporarily makes mapped segments writable/non-executable, applies all pointer updates, restores original protections, and flushes the instruction cache before import binding.
- Windows MSVC /W4 /WX tests cover supported opcode combinations, malformed encodings, out-of-range sites, duplicate sites, a successful Widget in-image rebase, and an invalid target rejected before mapping. Existing classic bind and Export Trie integration tests remain enabled.
- This is a narrow synthetic x86_64 MH_DYLIB classic pointer-rebase subset. Chained fixups, unsupported classic opcodes/types, rebases outside the same image, root executable rebasing, authentic Apple frameworks, Objective-C/Swift initialization, AppKit, and Xcode startup remain unsupported. See docs/architecture/xb9-66-classic-dylib-rebase.md.

## XB9-67: Bounded chained-fixup preflight

- Added a read-only x86_64 chained-fixup parser for the narrow DYLD_CHAINED_PTR_64_OFFSET format-6 subset. It validates import records and symbol names, page-bounded chains, file/VM pointer-site bounds, reserved bits, dependency ordinals, same-image rebase targets, and the
required zero high8 field in the narrow x86_64 rebase subset.
- The strict MH_DYLIB mapper now accepts one bounded LC_DYLD_CHAINED_FIXUPS payload only when it is inside __LINKEDIT and does not overlap other linkedit metadata. The payload offset and size are retained in mapping-plan version 3 and revalidated before allocation.
- Windows MSVC /W4 /WX fixtures cover format-6 bind/rebase metadata, all three import-record layouts, two-word chain traversal, malformed targets and ordinals, unsupported pointer formats/high8 values, truncated data, plan tampering, and pre-allocation rejection.
- **Boundary:** chained pointers are not applied and chained imports are not resolved to live addresses. The runtime adapter refuses to mark images with pending chained fixups as BOUND, and mixed classic/chained fixup streams are rejected. No memory writes, ASLR slide, pointer authentication, initializer execution, or authentic Apple framework compatibility is claimed. See docs/architecture/xb9-67-chained-fixups-preflight.md.

## XB9-68: Apply same-image chained rebases

- Added a chain-intent collector that returns validated pointer sites, rebase target offsets, bind import indices, and inline bind addends without changing the file or mapped image.
- The Windows runtime adapter now applies same-image format-6 chained rebases: it stages all destinations and actual Windows target addresses, changes all mapped segments to writable/non-executable only after staging succeeds, writes the full batch, restores original segment protections, and flushes the instruction cache.
- Mapping plan version 4 carries the validated chained pointer/bind/rebase counts, dependency count, and __TEXT preferred VM address. The applier checks these against a fresh chain collection before applying.
- Images containing chained bind sites still fail before BOUND; chained import symbol resolution is the next stage. Mixed classic/chained streams and unsupported formats remain rejected.
- **Boundary:** this is a narrow synthetic x86_64 format-6 rebase application test, not authentic Apple framework compatibility. See docs/architecture/xb9-68-chained-rebase-application.md.

## XB9-69: Decode chained bind import metadata

- Extended chain intents with the decoded library ordinal, absolute symbol-name file offset and length, signed import-record addend, and signed 8-bit pointer addend.
- Added one bounded import decoder shared by validation and intent collection for DYLD_CHAINED_IMPORT, DYLD_CHAINED_IMPORT_ADDEND, and DYLD_CHAINED_IMPORT_ADDEND64. Weak imports and negative special ordinals remain rejected; ordinal zero is retained as a self-image reference.
- Windows parser fixtures assert metadata extraction, signed 32-bit and 64-bit import addends, and ordinal-zero self lookup.
- The runtime adapter resolves each bind only against the exact discovered dependency selected by its library ordinal, or against the importing image for ordinal zero. It reuses the classic N_SECT / Export Trie resolver, combines import and inline pointer addends with overflow checks, and validates the full batch before changing segment protections.
- A synthetic two-dylib Windows transaction fixture verifies a single chained page containing both a same-image rebase and a dependency bind. The bind uses import addend -1 and inline pointer addend +2, and the importer receives the dependency's actual Windows host symbol address plus one. The rebase target is checked against the importer's own Windows host address. Segment protections are restored before the image may reach BOUND.
- **Boundary:** weak imports, negative special ordinals, flat/weak lookup, interposition/coalescing, re-export terminals outside the existing resolver subset, ARM64/ARM64E, and authentic Apple framework compatibility remain unsupported. See docs/architecture/xb9-69-chained-bind-import-resolution.md.

## XB9-70: Map a root MH_EXECUTE with its dependency transaction

- Added an application layer that revalidates the root executable's dependency and runpath metadata against recursive discovery, maps the root with the existing bounded x86_64 MH_EXECUTE loader, then maps/binds all non-root dylibs through the existing dependency transaction.
- The application result owns both the root mapping and the dependency mappings, with retryable cleanup when Windows refuses a mapping release. The API exposes LC_MAIN but leaves invocation to the caller.
- The Windows fixture builds a root executable with LC_LOAD_DYLIB, LC_RPATH, and one regular classic pointer bind. It verifies root metadata revalidation, rejects an out-of-range entry and a missing provider export, maps/binds the provider, checks the root pointer contains the provider's actual Windows host address, then enters only the controlled synthetic root stub and expects 42.
- **Boundary:** root weak/lazy/special-ordinal binds, root chained fixups, self-ordinal binds, initializers, Darwin argv/envp startup, Objective-C/Swift process startup, Apple frameworks, AppKit, and Xcode launch remain unsupported. See docs/architecture/xb9-71-root-classic-import-binding.md.

## XB9-71: Bind root MH_EXECUTE classic imports to mapped dylibs

- Extended the bounded root executable mapper to parse regular classic pointer-bind streams and retain bind intents plus segment metadata. Only positive dependency ordinals are accepted; weak/lazy, special ordinals, and self-symbol binds remain rejected.
- Added a root binding phase that runs only after the discovered dylib transaction has mapped and BOUND every provider. Each import is resolved through its exact root dependency ordinal and the shared N_SECT / Export Trie resolver.
- The complete root pointer batch is validated before segment protections change. Root segments are temporarily writable/non-executable, all pointers are applied together, and original protections are restored.
- Dependency mapping results now retain their immutable source file slices until release so the root binder can safely inspect provider symbol tables and export tries.
- **Boundary:** root chained fixups, weak/lazy/special binds, root self-ordinal lookup, initializers, process startup ABI, Objective-C/Swift startup, Apple frameworks, AppKit, and Xcode launch remain unsupported. See docs/architecture/xb9-71-root-classic-import-binding.md.

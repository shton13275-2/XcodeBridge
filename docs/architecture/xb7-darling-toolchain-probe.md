# XB7-4: Darling developer command-line toolchain probe

## Purpose

Extend the successful XB7-3b WSL2 Mach-O fixture test with a bounded inventory of developer command-line tools inside the same Darling environment. If `swiftc` is present, compile and run a tiny Swift program. Do not infer Swift support from the earlier C/Mach-O fixture.

## Probe behavior

`scripts/probe_darling_toolchain.py` runs inside the existing pinned Darling package environment and records whether these commands are discoverable:

- `clang`
- `swift`
- `swiftc`
- `xcodebuild`
- `xcrun`
- `xcode-select`

When `swiftc` is found, the probe records its version, compiles a small source file that uses only the Swift standard library, executes the result, and requires the exact output token `XCODEBRIDGE_SWIFT_EXECUTION_OK` plus zero exit codes for both compilation and execution.

The probe preserves partial output on timeout. An absent compiler is reported as `swiftc_not_installed`, not as a successful Swift test. A present compiler that fails to compile or run is a failing probe. A missing selected compiler target is recorded as an unsupported-toolchain observation and does not fail the CI harness; it is not counted as Swift support. The inventory itself is informational and does not claim that Xcode is installed.

The same probe is added to the Ubuntu-hosted and Windows-hosted WSL2 Darling jobs. The resulting observations are uploaded separately as `xb7-darling-toolchain-linux-observation` and included in `xb7-darling-runtime-wsl2-observation`.

## Why this is bounded

The existing CI installation deliberately installs the minimal Darling CLI package closure, not the full `cli_dev` component. Darling's build documentation describes `cli_dev` as the component intended for command-line software development and notes that it includes additional frameworks needed by parts of the Xcode CLI tools. This probe does not silently install more packages or download Apple's developer tools.

Darling's official `what to try` guide demonstrates compiling and running both C and Swift command-line programs when an Xcode SDK is installed:
- https://docs.darlinghq.org/what-to-try.html

Darling's shell documentation confirms that commands can be invoked directly through `darling shell` and that the host filesystem is available at `/Volumes/SystemRoot`:
- https://docs.darlinghq.org/darling-shell.html

Darling's build documentation distinguishes the `cli` and `cli_dev` components:
- https://docs.darlinghq.org/build-instructions.html

Apple documents that the Command Line Tools for Xcode package includes a toolchain, but `xcodebuild` and `xctrace` ship only with the full Xcode app:
- https://developer.apple.com/documentation/xcode/installing-the-command-line-tools
- https://developer.apple.com/documentation/xcode/xcode-command-line-tool-reference

Therefore, the presence or absence of `xcodebuild` must not be conflated with the ability to compile a Swift command-line program.

## Result interpretation

- `swiftc_compile_and_run_passed`: the discovered Swift compiler compiled and executed this minimal Swift source in the tested Darling environment.
- `swiftc_not_installed`: the tool inventory completed but the `swiftc` command entry point was not present.
- `swiftc_toolchain_missing`: the command entry point exists, but the selected developer directory does not contain its expected `usr/bin/swiftc` target.
- `swiftc_compile_failed` / `swiftc_run_failed`: the compiler was present but the corresponding operation failed.
- `incomplete`: the command timed out or did not emit the complete inventory markers; partial output is retained.
- `darling_start_failed`: the host could not start the Darling command.

A successful Swift fixture does not establish compatibility with SwiftUI, Combine, current Apple framework APIs, Apple SDKs, code signing, simulator tooling, or a complete Xcode build. A Darling upstream issue notes that current-Xcode Swift applications can still depend on Swift APIs in system frameworks that are not fully implemented there:
- https://github.com/darlinghq/darling/issues/2059

## Next decision

Inspect both uploaded toolchain observations before selecting a follow-up. If the selected `swiftc` target is missing, compare the recorded release package inventory with Darling's documented `cli_dev` component and Apple's Command Line Tools installation path. Do not assume that the Darling `cli_dev` component itself supplies Apple's Swift compiler, and do not install Apple's developer packages automatically. Do not download or install Apple developer packages automatically as part of this probe. If `swiftc` is present and the minimal fixture passes, add separate tests for Foundation and other framework initialization only after their prerequisites and licensing constraints are understood.


## First CI observation (2026-12-04)

Run: https://github.com/shton13275-2/XcodeBridge/actions/runs/47233519177

The probe completed in both the Ubuntu-hosted Darling environment and the Windows-hosted WSL2 Darling environment with the same result:

- Tool discovery completed and found command paths for `clang`, `swift`, `swiftc`, `xcodebuild`, `xcrun`, and `xcode-select`.
- The Darwin Mach-O fixture still passed in both environments. In the WSL2 job, the existing probe recorded `XCODEBRIDGE_DARLING_PROBE_OK` and the expected fixture exit code `23`.
- Invoking the discovered `swiftc` command did not launch a compiler. Darling's output says it attempted `/Library/Developer/DarlingCLT/usr/bin/swiftc` and then reported `Failed to execute program`. The `swiftc --version` attempt failed the same way; no Swift compilation or Swift program execution occurred.
- The initial probe recorded `swiftc_compile_failed`, compile exit code `1`, no run exit code, and no Swift success token. This status was too broad: the captured output showed a process-launch failure before compilation, not a Swift source diagnostic.
- The discovered `xcodebuild` shim reported: `xcodebuild requires Xcode installation, command line tools are insufficient.`
- The initial `xcrun --version` diagnostic was invalid because xcrun treated `--version` as a tool name. The probe now uses `xcrun --find swiftc` as a path lookup instead.

### Diagnostic correction

The probe now records a read-only inspection of the discovered `swiftc` path: symlink metadata and link target, file type, existence and executable status, nearby Swift tools, and matching entries in likely Darling toolchain directories. The listing uses basic shell utilities so it does not depend on GNU-only `find` options. It does not install, replace, or modify any toolchain files.

The parser now distinguishes `swiftc_launch_failed` from `swiftc_compile_failed`. The former means Darling failed to start the discovered executable; the latter is reserved for a launched compiler that returns a nonzero compile result. Both remain failing outcomes, and neither can be reported as a Swift pass.

### Selected developer-toolchain check

The completed follow-up run exposed an important detail: `command -v swiftc` resolves to `/usr/bin/swiftc`, but that file is only the command entry point. Its output shows it delegates to `xcrun swiftc`, which then attempts to execute `/Library/Developer/DarlingCLT/usr/bin/swiftc`. The CI log confirms that this invocation fails before compilation. The earlier diagnostics inspected `/usr/bin/swiftc` but did not inspect the selected developer-directory target, so they did not establish whether the actual compiler was installed.

The probe now inspects the exact target under the directory returned by `xcode-select --print-path`, records whether it exists, and reports `swiftc_toolchain_missing` when it does not. The invalid `xcrun --find swiftc` check was removed: in this Darling environment, the observed `xcrun` shim treated `--find` as a tool name rather than performing Apple's documented lookup operation.

The workflow also records the package names and versions present in the pinned Darling release archive before installing the existing minimal package closure. This will establish whether the release provides a separate developer CLI package that can be tested without guessing its package name or installing it blindly.

The CI failure is therefore caused by the Swift tool invocation failing after successful command discovery, not by the Mach-O fixture or WSL2 boot test. A command path returned by `command -v` is not proof that the underlying compiler executable can launch.

### Follow-up

Run the updated probe and inspect both Ubuntu and WSL2 artifacts. Use the path diagnostics to determine whether the discovered path is a missing/broken shim, a non-executable file, a missing compiler driver, or a Darling loader/runtime issue. Do not install or fetch additional Apple developer components as part of this diagnostic. Decide on any package changes only after comparing the observed files with Darling's documented package/component layout.

## Evidence boundary

This stage inventories tools in the exact pinned Darling package environment used by CI. It does not claim that an actual Xcode.app or Apple's Command Line Tools package has been installed.


## Follow-up run (2026-12-04)

Run: https://github.com/actions/runs/47235545632

Both Ubuntu-hosted Darling and WSL2-hosted Darling reproduced `swiftc_launch_failed`. The Mach-O fixture itself passed in the Ubuntu-hosted Darling job, while the WSL2 job failed its overall script after the toolchain probe returned exit code 1. The selected developer directory reported by `xcode-select` is `/Library/Developer/DarlingCLT/`. The `/usr/bin/swiftc` entry point exists and is executable, but the failure output shows an attempted launch of `/Library/Developer/DarlingCLT/usr/bin/swiftc`. The prior probe did not inspect that exact target, so the missing-target explanation remains to be confirmed by the new diagnostic.

The same logs show that `xcrun --find swiftc` is not a valid diagnostic for the currently installed Darling `xcrun` shim: it attempted to launch a path ending in `/--find`. A stale copy of this invocation remained at the end of the guest script despite the earlier correction; the follow-up removes that remaining invocation. The `swiftc_toolchain_missing` result is retained as an explicit unsupported-toolchain observation without making the overall CI harness fail.


## Latest follow-up run (2026-12-04)

Run: https://github.com/shton13275-2/XcodeBridge/actions/runs/47237989454

The diagnostics confirmed that `/usr/bin/swiftc` is a Mach-O command shim, while the selected target `/Library/Developer/DarlingCLT/usr/bin/swiftc` does not exist in the installed Darling prefix. Therefore no Swift source compilation was successfully performed. The probe recorded `swiftc_toolchain_missing`; this is an unsupported-toolchain finding, not a passing Swift test.

The run also exposed two harness defects: the guest script still contained a stale `xcrun --find swiftc` block, and the probe's exit-code policy treated the confirmed missing selected target as a CI failure despite the documented informational behavior. Both are corrected in the current change. The WSL2 kernel boot, Darwin fixture build, and native Linux loader boundary completed successfully. The Darling runtime jobs reached the toolchain observation but reported failure because of the toolchain status exit code; the next run will verify that the harness records this unsupported state without failing the CI job.

## Validation run #58 (2026-12-04)

Run: https://github.com/shton13275-2/XcodeBridge/actions/runs/47241294430

The run completed successfully across all six jobs. The separate Python test workflow for the same commit also completed successfully: https://github.com/shton13275-2/XcodeBridge/actions/runs/47241294374

Both the Ubuntu-hosted and WSL2-hosted Darling observations report the same result:

- All six command names are discoverable in the Darling shell: `clang`, `swift`, `swiftc`, `xcodebuild`, `xcrun`, and `xcode-select`.
- `/usr/bin/swiftc` is a Mach-O command shim, not the compiler payload.
- `xcode-select --print-path` selects `/Library/Developer/DarlingCLT/`.
- The expected target `/Library/Developer/DarlingCLT/usr/bin/swiftc` does not exist.
- The shim therefore fails before invoking a Swift compiler. No Swift source compilation or execution occurred, and the success token was not observed.
- The probe reports `swiftc_toolchain_missing` as an informational unsupported-toolchain result. The CI job succeeds because this finding is not a harness failure.
- The Darwin Mach-O fixture and WSL2 execution path continue to pass.
- The `xcodebuild` shim reports that an Xcode installation is required; this is a separate observation and does not establish the availability of a Swift compiler.

The package inventory output includes `darling-cli-devenv-gui-common` and `darling-cli-devenv-gui-stubs-common` in the pinned release archive. The tested installation still installs the explicit minimal closure `darling-core`, `darling-system`, `darling-cli`, `darling-cli-gui-common`, and `darling-cli-python2-common`. The successful run does not show that the extra development-environment packages provide a Swift compiler; that must be verified from package metadata and contents before changing the installation set.

## Next investigation

Darling's current build documentation describes `cli_dev` as a build component that includes `cli`, script runtimes, and additional targets needed by some Xcode command-line tools. This is a component definition, not proof that a prebuilt release package supplies Apple's `swiftc`. Darling's installation documentation separately describes installing Xcode or Apple's Command Line Tools and notes that both are subject to Apple's EULA:

- https://docs.darlinghq.org/build-instructions.html
- https://docs.darlinghq.org/installing-software.html

Next, compare the exact pinned archive package metadata and installed file lists with the documented `cli_dev` component. Do not infer a compiler from package naming, do not silently expand the CI package closure, and do not automatically download or install Apple developer tools. If no compiler payload is present in the permitted pinned package set, record Swift CLI compilation as unavailable in this environment and keep later framework/GUI/Xcode claims blocked.


## Package-content inspection added

The workflow now performs a read-only inspection of every pinned archive package matching `darling-cli-devenv*.deb` in both the Ubuntu and WSL2 paths before installing the existing minimal runtime closure. It records each candidate package's Debian metadata and searches its file list for executable/tool entries named `swift`, `swiftc`, `swift-driver`, `swift-frontend`, or `xcrun`.

This inspection does not install the candidate packages or change the existing Darling runtime package set. Its purpose is to establish whether the pinned release actually ships the expected developer tools before any package-selection change is considered. The new inspection has been committed, but its output is not yet validated by a subsequent CI run.

## Package-boundary conclusion (2026-12-04)

The pinned Darling release archive inspected by CI #63 contains these package names at version `0.1.20260609~noble`:

`darling-cli-devenv-gui-common`, `darling-cli-devenv-gui-stubs-common`, `darling-cli-extra`, `darling-cli-gui-common`, `darling-cli-python2-common`, `darling-cli`, `darling-core`, `darling-extra`, `darling-ffi`, `darling-gui-stubs`, `darling-gui`, `darling-iokitd`, `darling-iosurface`, `darling-jsc-webkit-common`, `darling-jsc`, `darling-perl`, `darling-pyobjc`, `darling-python2`, `darling-ruby`, and `darling-system`.

The read-only file-list inspection of both `darling-cli-devenv-gui-common` and `darling-cli-devenv-gui-stubs-common` found no entries matching `swift`, `swiftc`, `swift-driver`, `swift-frontend`, or `xcrun` in either host environment. The package metadata shows that the stubs package depends on the common package. The existing runtime install still uses the five-package minimal CLI closure; it does not install these two developer-environment GUI packages.

Darling's build documentation describes `cli_dev` as a **CMake build component**, not as a single Debian package name. It includes `cli`, the Python/Ruby/Perl runtimes, and selected GUI-related targets needed by some Xcode command-line tools. The pinned archive's package names do not provide a one-to-one `cli_dev` package mapping in the evidence collected so far. Therefore, do not infer that installing `darling-cli-devenv-gui-common`, `darling-cli-extra`, or the language-runtime packages is equivalent to building/installing the full `cli_dev` component.

Darling's official software-installation guide says command-line developer tools such as Clang and LLDB can be installed by installing Xcode or Apple's standalone Command Line Tools, and explicitly notes Apple's EULA applies to both. No Apple software was downloaded or installed in this project. This is a separate possible environment path, not evidence that the pinned Darling release contains Apple's compiler.

Darling's official known-nonfunctional-software page currently lists the Xcode GUI among applications that do not work. Accordingly, the project must keep the GUI milestone blocked as an unsupported known limitation rather than imply that a successful CLI fixture advances Xcode IDE launch.

Sources:
- Darling build components: https://docs.darlinghq.org/build-instructions.html
- Darling software installation and developer tools: https://docs.darlinghq.org/installing-software.html
- Darling known non-functional software: https://docs.darlinghq.org/known-nonfunctional-software.html
- CI #63 package inventory and file-list observations: https://github.com/actions/runs/47244785742

## Next bounded experiment

Do not expand the installed package closure based only on package names. The next safe experiment is to record package metadata and file-list matches for the remaining CLI-related packages already present in the pinned archive (`darling-cli`, `darling-cli-gui-common`, `darling-cli-python2-common`, `darling-perl`, `darling-python2`, `darling-ruby`, and `darling-cli-extra`) without installing them. This will determine whether any of those archive packages actually contains a Swift compiler payload or whether the current release archive provides no such payload. Keep Apple's separately licensed developer tools out of automated CI.

### Expanded archive inspection

The workflow's read-only package scan has now been broadened in both Ubuntu and WSL2 jobs. It examines all archive packages matching `darling-cli*.deb` plus the `darling-perl`, `darling-python2`, and `darling-ruby` runtime packages. For each candidate it records package metadata and checks the package file list for Swift compiler and `xcrun` entries. This remains inspection-only: it does not install or alter the package closure. Results await the next CI run.


## Expanded package-inspection shell correction (2026-12-04)

The first CI run after adding the expanded archive scan failed before completing the package inventory. The Ubuntu job reported a Bash syntax error near `(`; the WSL2 guest reported an unmatched-parenthesis syntax error in the same inspection command. The workflow block contained doubled backslashes before the `find` expression's grouping parentheses. Because this is a YAML literal block passed directly to Bash, those backslashes were not YAML escapes. The workflow now uses one backslash before each grouping parenthesis in both the Ubuntu and WSL2 inspection commands. This is a workflow quoting/syntax correction; it does not change the inspected package set or install behavior. Validation is pending a run for the corrected commit.

## Expanded archive inspection validation — CI #68 (2026-12-04)

Run: https://github.com/shton13275-2/XcodeBridge/actions/runs/47247486535

All six jobs completed successfully, including the Ubuntu-hosted Darling probe, WSL2 boot, WSL2-hosted Darling probe, Linux loader boundary, fixture build, and Python harness tests. The package inspection ran in both Darling environments.

The expanded package scan clarified an important distinction that the earlier narrow scan did not capture:

- The `darling-cli` archive package contains Mach-O command entry-point shims at `/usr/libexec/darling/usr/bin/swift`, `swiftc`, and `xcrun`.
- It also contains an `xcrun` shim under `/usr/libexec/darling/Library/Developer/DarlingCLT/usr/bin/xcrun`.
- The scan did not show a `swift-driver` or `swift-frontend` payload in the inspected CLI/runtime packages.
- After installation, `command -v swiftc` resolves to `/usr/bin/swiftc`, but the selected developer directory is `/Library/Developer/DarlingCLT/` and its expected `usr/bin/swiftc` target is absent in both environments.
- Invoking the shim therefore fails before a Swift compiler can process source code. The observation remains `swiftc_toolchain_missing`; no Swift compile or execution pass is claimed.
- The `xcodebuild` shim reports that a full Xcode installation is required.

The earlier statement that the two `darling-cli-devenv-gui*` packages had no matching Swift tools remains accurate for those two packages only. The expanded scan found the command shims in `darling-cli`; it did not find evidence of the compiler backend. This distinction is now reflected in the README.

### XB7-4 conclusion

The pinned Darling release archive provides command-name shims, but the inspected package set does not provide an executable Swift compiler at the developer-directory path selected by `xcode-select`. Under this exact pinned release and CI setup, Swift CLI compilation is unavailable. This conclusion is bounded to the inspected archive and installation configuration; it is not a claim about every possible Darling build or a separately installed Apple toolchain.

### Next bounded probe: XB7-5

Test `clang` independently rather than assuming its command shim works because the Mach-O fixture passed. The fixture used in XB7-3b was compiled on a macOS runner, not inside Darling. XB7-5 should inspect the selected Clang target and, only when launch prerequisites exist, compile and execute a tiny C program using the standard C library. Keep package installation unchanged and report command discovery, compiler launch, compilation, and execution as separate observations.

## XB7-5: Darling Clang CLI compile/run probe

### Purpose

XB7-5 tests the `clang` command independently of the existing Mach-O fixture. That fixture is produced on a macOS GitHub runner and only demonstrates that the resulting Mach-O executable can run through Darling; it does not demonstrate that Darling itself can compile C source.

### Probe behavior

- Record the discovered `clang` command path.
- Query the developer directory selected by `xcode-select` and check whether its `usr/bin/clang` target exists.
- Record `clang --version` output.
- If `clang` is discoverable, compile a tiny C program that includes `stdio.h` and prints `XCODEBRIDGE_CLANG_EXECUTION_OK`.
- Execute the resulting program and record compile and run exit codes independently.
- Record `clang_status` separately from the Swift `status`, so one tool's failure cannot be mistaken for the other tool's result.

Possible Clang outcomes include `clang_not_installed`, `clang_toolchain_missing`, `clang_launch_failed`, `clang_compile_failed`, `clang_run_failed`, and `clang_compile_and_run_passed`. Missing selected compiler targets are informational observations; a discovered compiler that launches but fails compilation or execution is a probe failure.

The probe does not install additional Darling packages, download Apple developer tools, or change the existing package closure. It runs in both the Ubuntu-hosted Darling job and the Windows-hosted WSL2 Darling job.

### Evidence boundary

A passing C fixture would demonstrate only this minimal C standard-library compile/run path in the exact pinned Darling environment. It would not establish Objective-C, AppKit, Foundation, Xcode SDK completeness, `xcodebuild`, signing, simulator tooling, Xcode GUI launch, or a complete Xcode build workflow.



## XB7-5 validation result — CI run #47254889565 (2026-12-04)

Run: https://github.com/actions/runs/47254889565

All six jobs completed successfully, including the Ubuntu-hosted Darling and Windows-hosted WSL2 Darling jobs. The independent Python test workflow also passed (https://github.com/actions/runs/47254889700), as did the Windows API probe workflow (https://github.com/actions/runs/47254889746).

Both Darling environments produced the same Clang observation:

- `command -v clang` resolves to `/usr/bin/clang`.
- The resolved file is a 12,660-byte x86_64 Mach-O executable. The probe identifies it as a command shim; its invocation output confirms that it delegates through the selected developer directory.
- `xcode-select --print-path` selects `/Library/Developer/DarlingCLT/`.
- The selected target `/Library/Developer/DarlingCLT/usr/bin/clang` does not exist.
- `clang --version` reports `Failed to execute program /Library/Developer/DarlingCLT/usr/bin/clang`.
- The structured result is `clang_toolchain_missing`; `clang_target_exists` is false and no Clang success token was observed.

The probe's recorded compile exit code is 1, but because the selected target is already confirmed missing, this is not evidence of a compiler rejecting C source. The run did not reach a functioning compiler, and no C compilation or executable run was demonstrated. Do not describe the C source as having a compile error.

The WSL2 Darling Mach-O fixture job itself completed successfully. This remains separate evidence: the fixture was built on a macOS runner and executed through Darling; it does not show that Clang or Swift compiled source inside Darling.

### XB7-5 conclusion

Under the exact pinned Darling release and package closure used by these CI jobs, both the Swift and Clang command names resolve to Mach-O command shims, but their selected developer-directory compiler targets are absent. Neither Swift nor C compilation has been demonstrated inside either tested Darling environment. This finding is bounded to the tested release archive and installation configuration; it is not a claim about every possible Darling build or a separately provisioned Apple developer toolchain.

### Next investigation: XB7-6

Before changing the package installation set, inspect the pinned archive's remaining CLI-related package metadata and file lists as read-only evidence. In particular, do not infer that a package named for a development environment supplies Apple's Clang or Swift compiler. Keep Apple's separately licensed developer tools out of automated CI and do not download or install them as part of this investigation. If the pinned archive contains no compiler payload, document that boundary and consider a separately scoped host-toolchain/SDK investigation rather than repeatedly invoking missing Darling shims.


## XB7-6: Read-only compiler, linker, and SDK package inventory

### Purpose

XB7-5 showed that the selected Clang compiler target is absent in both tested Darling environments. XB7-6 checks the complete pinned release archive before considering any package-set change. It searches every extracted `.deb` archive package, not only the packages currently installed by the CI probe.

### Inventory behavior

`scripts/inspect_darling_toolchain_packages.py`:

- Reads package name, version, and dependency metadata with `dpkg-deb -f`.
- Reads archive file lists with `dpkg-deb --contents`.
- Records candidate compiler and linker entry points, including Clang, LLVM tools, linker binaries, Swift compiler tools, `xcrun`, and `xcodebuild`.
- Records selected macOS/iOS SDK directory names and representative C/Apple framework headers and library names when present.
- Produces structured JSON for review.

The script is inspection-only. It does not extract package payloads into the system, install packages, modify the existing Darling package closure, or download Apple developer tools. The same inventory runs against the pinned archive in Ubuntu and WSL2. The WSL2 JSON report is included in the existing observation artifact.

### Validation

The package inventory is covered by Python unit tests for compiler/linker/SDK matching, metadata extraction, irrelevant-file filtering, and an empty archive. The CI run is required before drawing conclusions about the pinned archive. A package-name match is only a file-list observation; it does not prove that a tool is executable, compatible with Darling, or usable with a complete SDK.

### Evidence boundary

This stage can establish whether the pinned release archive contains file entries with expected toolchain/SDK names. It cannot establish that a candidate binary launches, that a complete compiler driver and linker work together, that headers and libraries form a usable Apple SDK, or that Xcode can build an application. Any follow-up execution test must remain separately scoped and must not silently install additional packages.


## XB7-6 validation result — CI run #47256335791 (2026-12-04)

Run: https://github.com/actions/runs/47256335791

All six jobs completed successfully. The run includes the Darwin fixture build, local harness validation, Linux native-loader boundary, Ubuntu-hosted Darling execution, WSL2 startup, and Darling execution inside WSL2. The WSL2 Darling job uploaded the JSON package inventory as part of `xb7-darling-runtime-wsl2-observation`; the separate Ubuntu toolchain observation and other diagnostic artifacts were also uploaded. The WSL2 runtime observation artifact is available until 2026-12-18 and has SHA-256 digest `b98bb1d31756e2f3ac215d8d8e84551828fdbd7471e0d9c2c4c096790227b736`.

Both environments inspected the same pinned Darling release archive and reported 21 Debian packages. The Ubuntu log explicitly records version `0.1.20260609~noble` for the inspected Darling packages; the WSL2 job generated the inventory JSON from its downloaded copy of the pinned archive. The expanded package listing shows that:

- `darling-cli` contains ten candidate command entries: `clang`, `clang++`, `ld`, `llvm-g++`, `llvm-gcc`, `swift`, `swiftc`, `xcodebuild`, and two `xcrun` locations.
- The listed command entries are package payload paths only. Earlier runtime diagnostics identify the installed `clang` and `swiftc` commands as Mach-O shims that delegate to selected developer-directory targets.
- No `swift-driver` or `swift-frontend` compiler backend was observed in the inspected CLI/runtime package set.
- The selected targets `/Library/Developer/DarlingCLT/usr/bin/clang` and `/Library/Developer/DarlingCLT/usr/bin/swiftc` are absent in both tested Darling environments. Neither compiler completed a source compile/run test.
- The inventory did not establish a usable macOS/iOS SDK payload. Candidate filename matches, where present, must not be interpreted as proof of a complete or usable SDK.

The WSL2 job also completed the prebuilt Darwin Mach-O fixture test successfully. That fixture was built on a macOS runner; it does not demonstrate compilation inside Darling. CI success here validates the inventory and test harness, not Xcode, Swift, Clang, SDK, or GUI support.

### XB7-6 conclusion

For the exact pinned Darling archive and installation configuration tested in CI run #47256335791, the package inventory exposes command shims but does not establish an executable Swift or Clang compiler toolchain or a usable Apple SDK. The result is bounded to the inspected archive and this CI setup; it is not a claim about every Darling build or a separately provisioned host toolchain.

### Next stage: XB7-7 host-toolchain and SDK boundary investigation

Do not keep expanding the Darling package closure based only on command names or package names. XB7-7 should separately investigate whether a host-side compiler and a legally and technically available SDK can support a narrowly defined build path, while keeping the following boundaries explicit:

1. Host compiler execution is not the same as running Apple's compiler inside Darling.
2. A compiler accepting source is not proof that the required Apple SDK headers, libraries, frameworks, or ABI are complete.
3. A minimal command-line fixture is not proof of Objective-C, SwiftUI, AppKit, simulator, signing, or full Xcode compatibility.
4. Do not automatically download or install Apple's developer tools or SDKs. Document licensing and source requirements before any such experiment.
5. Preserve the existing Darling Mach-O fixture as a separate runtime test and report every compile, link, and execution result independently.

XB7-7 should begin with a read-only capability and provenance inventory of tools and SDKs already available on the CI host, then define a minimal, reproducible compile/link/run fixture only if its prerequisites are present. No change to the Darling package installation set is justified by XB7-6 alone.

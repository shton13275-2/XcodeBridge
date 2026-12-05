# XB9-3a: GNUstep GUI headless-test feasibility

## Decision

**A Linux headless GUI test path is technically feasible.** This is now supported by the current upstream `gnustep/libs-gui` GitHub Actions workflow, not merely inferred from the presence of test source files.

This stage records upstream CI evidence and defines a safe, reproducible next step. It does not claim that XcodeBridge has run GNUstep's tests or that GNUstep is AppKit-compatible.

## Evidence inspected (2026-12-05)

Upstream repository: https://github.com/gnustep/libs-gui  
Inspected upstream commit: `2c6eaf39892e1942c57a434b59979cc48b9dc9ec`  
Workflow: https://github.com/gnustep/libs-gui/blob/master/.github/workflows/main.yml  
Test entry point: https://github.com/gnustep/libs-gui/blob/master/Tests/GNUmakefile  
GUI test makefile: https://github.com/gnustep/libs-gui/blob/master/Tests/gui/GNUmakefile.super

The current upstream workflow contains two relevant Linux paths:

1. The regular Ubuntu 24.04 matrix builds GNUstep GUI and runs `make check`. The workflow comments that `libs-back` is disabled there because of various test failures.
2. A separate `linux-headless` job explicitly builds `libs-back` with `--enable-graphics=cairo`, installs Xvfb, starts `gdnc`, and runs `xvfb-run -a make check`. Its comment says the Cairo backend is required to run GUI tests rather than skip them on the headless runner.

The GUI test entry point `Tests/GNUmakefile` invokes `gnustep-tests gui` through `make check`. The GUI test makefiles add the in-tree GUI headers and library paths, so the test suite is intended to run against the just-built library.

## What this proves

- GNUstep upstream has an established Ubuntu 24.04 + Cairo + Xvfb route for running its GUI test suite without a physical display.
- The test path is more involved than simply installing Xvfb: the workflow builds the GNUstep make/base dependencies, GNUstep GUI, and `libs-back` Cairo backend, then starts the distributed notification server before the suite.
- The upstream workflow itself acknowledges that GUI/backend tests are not interchangeable with the ordinary headless build path.

## What this does not prove

- XcodeBridge has not run this upstream suite in this stage.
- A passing GNUstep test suite would validate the tested GNUstep revision and backend only; it would not establish Apple AppKit behavior, Apple Objective-C ABI identity, macOS window-server behavior, CoreGraphics parity, or Xcode compatibility.
- Xvfb is a virtual X display server, not a macOS WindowServer.
- The upstream CI recipe does not establish that GNUstep's experimental Windows GUI toolchain is reliable.

## Reproducible test strategy for the next stage

The next implementation stage should add an isolated, manually triggerable GitHub Actions job that:

1. Pins the GNUstep GUI source to the inspected commit above (rather than tracking a moving `master`).
2. Uses Ubuntu 24.04 and the same dependency/build sequence as upstream's `linux-headless` job.
3. Builds the Cairo backend and runs `gdnc` plus `xvfb-run -a make check`.
4. Uploads `config.log` and `Tests/tests.log` even on failure.
5. Uses an explicit timeout and reports the upstream commit and test outcome in the job summary.
6. Does not download, install, cache, or upload Apple SDKs, Xcode, or Apple framework binaries.

Before enabling it as a required check, compare the job's dependency script with the pinned upstream workflow and confirm the run is testing the pinned commit. Do not weaken failure handling by treating skipped GUI tests as passes.

## Scope boundary

This is a GNUstep baseline/reproducibility test, not a test of XcodeBridge's own AppKit implementation (none is claimed here). Any future XcodeBridge compatibility work must add project-owned tests for specific API/behavior contracts and keep their results separate from upstream GNUstep test results.

## Sources

- GNUstep GUI current CI workflow: https://github.com/gnustep/libs-gui/blob/master/.github/workflows/main.yml
- GNUstep GUI test entry point: https://github.com/gnustep/libs-gui/blob/master/Tests/GNUmakefile
- GNUstep GUI test makefile: https://github.com/gnustep/libs-gui/blob/master/Tests/gui/GNUmakefile.super
- GNUstep GUI installation requirements: https://github.com/gnustep/libs-gui/blob/master/INSTALL


## XB9-3b implementation: pinned GitHub Actions baseline

A dedicated workflow has been added at `.github/workflows/xb9-gnustep-headless.yml`.

### Pinned source revisions

| Component | Commit |
|---|---|
| `libs-gui` (test subject) | `2c6eaf39892e1942c57a434b59979cc48b9dc9ec` |
| `tools-make` | `f5ca397bd33dad080391dc93609b03a76544b1a2` |
| `libobjc2` | `d0b8a0401d030a23e1ca1218290b83b9ba892ed6` |
| `swift-corelibs-libdispatch` | `20b4c8b2e168a20a661edf8ce9c2bcc6dc79793b` |
| `libs-base` | `cc09f3f1857373e7b76256ed29ee6ee41d9f76f0` |
| `libs-back` | `6e815e92b4892322e259d1fdc8a2f5307d29f3b7` |

These revisions were read from the respective public GitHub commit endpoints on 2026-12-05. The workflow checks out each exact commit and verifies the resulting `HEAD` SHA before building. The Ubuntu runner image and apt package repository are not immutable snapshots; the workflow captures installed package versions as an artifact to make that environmental input visible.

### Workflow behavior

- Runs on Ubuntu 24.04 with a 90-minute job timeout.
- Uses Clang with the GNUstep 2.2 runtime configuration, following the upstream headless job's build path.
- Builds the Objective-C runtime and libdispatch before GNUstep Make, then builds GNUstep Base, GUI, and the Cairo backend.
- Starts `gdnc` and executes the upstream GUI suite with `xvfb-run -a make check`.
- Uploads configure logs, test logs, CMake cache metadata, and installed system package versions even when the job fails.
- Does not use Apple SDKs, Xcode, Apple framework binaries, or private Apple components.

### Validation status

The workflow and documentation were committed to the XB9-3a branch and are awaiting a GitHub Actions run from the follow-up PR. YAML/source inspection is not a substitute for an executed CI run. Until the job finishes, build and test success remain **unverified**.

A successful run will establish only that this pinned GNUstep GUI revision and its selected Linux Cairo/Xvfb stack pass the upstream test suite. It will not establish Apple AppKit equivalence, Apple ABI compatibility, macOS WindowServer behavior, or Xcode compatibility.

# XB9-3a: GNUstep GUI headless-test feasibility

## Decision

**A Linux headless GUI test path is technically feasible.** This is supported by the current upstream `gnustep/libs-gui` GitHub Actions workflow, not merely inferred from the presence of test source files.

This stage records upstream CI evidence and defines a safe, reproducible next step. It does not claim that GNUstep is Apple AppKit-compatible.

## Evidence inspected (2026-12-05)

Upstream repository: https://github.com/gnustep/libs-gui  
Inspected upstream commit: `2c6eaf39892e1942c57a434b59979cc48b9dc9ec`  
Workflow: https://github.com/gnustep/libs-gui/blob/master/.github/workflows/main.yml  
Test entry point: https://github.com/gnustep/libs-gui/blob/master/Tests/GNUmakefile  
GUI test makefile: https://github.com/gnustep/libs-gui/blob/master/Tests/gui/GNUmakefile.super

The upstream workflow contains two relevant Linux paths:

1. The regular Ubuntu 24.04 matrix builds GNUstep GUI and runs `make check`. The workflow comments that `libs-back` is disabled there because of various test failures.
2. A separate `linux-headless` job explicitly builds `libs-back` with `--enable-graphics=cairo`, installs Xvfb, starts `gdnc`, and runs `xvfb-run -a make check`. Its comment says the Cairo backend is required to run GUI tests rather than skip them on the headless runner.

The GUI test entry point `Tests/GNUmakefile` invokes `gnustep-tests gui` through `make check`.

## What this proves

- GNUstep upstream has an established Ubuntu 24.04 + Cairo + Xvfb route for running its GUI test suite without a physical display.
- The test path builds the GNUstep dependencies, GNUstep GUI, and `libs-back` Cairo backend, then starts the distributed notification server before the suite.

## What this does not prove

- Passing GNUstep tests validate only the tested GNUstep revision and backend; they do not establish Apple AppKit behavior, Apple Objective-C ABI identity, macOS WindowServer behavior, CoreGraphics parity, or Xcode compatibility.
- Xvfb is a virtual X display server, not a macOS WindowServer.
- This Linux workflow does not establish that GNUstep's experimental Windows GUI toolchain is reliable.

## XB9-3b implementation: pinned GitHub Actions baseline

Workflow: `.github/workflows/xb9-gnustep-headless.yml`

### Pinned source revisions

| Component | Commit |
|---|---|
| `libs-gui` (test subject) | `2c6eaf39892e1942c57a434b59979cc48b9dc9ec` |
| `tools-make` | `f5ca397bd33dad080391dc93609b03a76544b1a2` |
| `libobjc2` | `d0b8a0401d030a23e1ca1218290b83b9ba892ed6` |
| `swift-corelibs-libdispatch` | `20b4c8b2e168a20a661edf8ce9c2bcc6dc79793b` |
| `libs-base` | `cc09f3f1857373e7b76256ed29ee6ee41d9f76f0` |
| `libs-back` | `6e815e92b4892322e259d1fdc8a2f5307d29f3b7` |

Each checkout is verified against its exact commit. Ubuntu runner and apt repository snapshots are not immutable; installed package versions are captured as an artifact.

### Workflow behavior

- Ubuntu 24.04, 90-minute timeout, Clang, GNUstep 2.2 runtime configuration.
- Builds Objective-C runtime, libdispatch, GNUstep Make, Base, GUI, and Cairo backend.
- Starts `gdnc` and runs `xvfb-run -a make check`.
- Uploads configure/test logs, CMake cache metadata, and installed package versions on success or failure.
- Does not download, copy, cache, install, or use Apple SDKs, Xcode, Apple framework binaries, or private Apple components.

### First CI result: run #9

Run: https://github.com/actions/runs/47464084880  
Artifact: https://github.com/actions/runs/47464084880/artifacts/15907523412

The first run failed during GNUstep Base because Bash `set -u` treated the unset shell-specific variable `ZSH_VERSION` as an error while sourcing `GNUstep.sh`. GNUstep GUI, Cairo, and GUI tests were not reached. This was a workflow shell-compatibility issue, not an AppKit compatibility result.

The run also exposed shell command substitution in summary strings. The workflow was corrected to retain `errexit` and `pipefail` while disabling `nounset` in steps that source `GNUstep.sh`; summary output was corrected as well.

### Follow-up CI result: run #16 (2026-12-05)

<badge>Run succeeded</badge>

Run: https://github.com/actions/runs/47465123463  
Head commit: `46a0eeba0d35478af8259d9494028bb70950e0df`  
Artifact: https://github.com/actions/runs/47465123463/artifacts/15908769947

All workflow steps completed successfully:

- Objective-C runtime build/install: success
- libdispatch build/install: success
- GNUstep Make build/install: success
- GNUstep Base build/install: success
- GNUstep GUI build/install: success
- Cairo backend build/install: success
- Upstream GUI test suite under Xvfb: success
- Log artifact upload: success

The upstream test output reports:

| Result | Count |
|---|---:|
| Passed tests | 4,940 |
| Skipped sets | 6 |
| Failed tests | 0 |

The test runner ended with `All OK!`. Some tests were skipped because the required support was unavailable in this Linux build; the run log specifically notes unavailable OpenGL pixel format and PDF page rendering for some test sets. Therefore, this is a successful run with documented skips, not a claim that every optional test path executed.

### Interpretation and limits

This confirms that the pinned GNUstep GUI source revision builds with the selected GNUstep 2.2 runtime stack and Cairo backend on Ubuntu 24.04, and that its upstream headless GUI test suite passes 4,940 tests with six skipped sets.

It does **not** establish Apple AppKit equivalence, Apple Objective-C ABI compatibility, macOS WindowServer behavior, CoreGraphics compatibility, Xcode IDE launch, or the ability to run Xcode on Windows. The tests are GNUstep's own tests against GNUstep's implementation.

## Scope boundary

This is an upstream GNUstep baseline/reproducibility test, not a test of an XcodeBridge AppKit implementation. Future work must add project-owned tests for specific compatibility contracts and report those separately from upstream GNUstep results.

## Sources

- GNUstep GUI CI workflow: https://github.com/gnustep/libs-gui/blob/master/.github/workflows/main.yml
- GNUstep GUI test entry point: https://github.com/gnustep/libs-gui/blob/master/Tests/GNUmakefile
- GNUstep GUI test makefile: https://github.com/gnustep/libs-gui/blob/master/Tests/gui/GNUmakefile.super
- GNUstep GUI installation requirements: https://github.com/gnustep/libs-gui/blob/master/INSTALL

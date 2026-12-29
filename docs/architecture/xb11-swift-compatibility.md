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
  is pinned at 6.2-RELEASE x86_64. Its checksum in tests/xb11/cross/install.sh
  comes from an archive verified with the [Swift 6.x release key](https://www.swift.org/keys/active/),
  fingerprint 52BB7E3DE28A71BE22EC05FFEF80A866B47A981F. CI verifies the pin before extraction.
- Run both original sources as Linux controls. Swift emits optimized x86_64 LLVM IR
  using Linux modules with autolinking disabled. A fixture-specific script maps the
  section names, rejecting unexpected sections. The matching Clang backend selects
  the Mach-O target. Ubuntu ld64.lld links against small, project-authored symbol
  declarations. CI records the imports. All runtime implementations come from Darling.
- This experiment assumes compatible calling conventions and data layouts only for
  the individually tested paths. The method cannot translate arbitrary Linux APIs,
  Darwin modules or Swift ABIs. Do not infer general Swift compatibility.
- swift-basic uses the unchanged Swift array reduction and print. swift-characters
  imports Foundation and calls CharacterSet.decimalDigits.contains with a digit and a
  letter. The build verifies both dynamic imports. swift-bridge separately sends
  Swift text and bytes through a C adapter to NSString and NSData. These tests are
  distinct from importing the original NSString/Data program using a guest compiler.
- Each host verifies identical executable checksums, the Mach-O header, an exact
  success line and exit 0. The workflow only uploads project fixtures and reports.
  No SDK or third-party runtime is uploaded.

### XB12

The independent C/Objective-C test opens AppKit under Xvfb. It creates a named
window and text field, checks title and edited text, observes visibility before
and after hiding, and exits. A separate X11 observer must see that exact title
with IsViewable while it is open. This covers a virtual display on the CI host.
Windows desktop integration, input handling and Xcode itself remain untested.

Reproduce on fresh Ubuntu CI hosts with the checked-in workflow. Its Linux build
uses bash tests/xb11/cross/build.sh OUT with XB_SWIFT_BIN set to the pinned
toolchain's usr/bin, and XB_LLD defaults to /usr/bin/lld-18 in Darwin mode. Run the original
XB10 installer on each disposable runtime host before tests/xb11/run_nightly.sh.
Keep runtime and guest compiler reports separate. A missing report fails its check.

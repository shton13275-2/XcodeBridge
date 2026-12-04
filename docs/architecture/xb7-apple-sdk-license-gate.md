# XB7-11: Apple SDK distribution and license gate

## Purpose

XB7-8 through XB7-10 demonstrated a narrow technical distinction:

- The tested Windows 2025 and Ubuntu 24.04 host Clang installations can emit Darwin Mach-O objects and link a minimal dylib without an Apple SDK.
- Neither runner exposed a macOS SDK candidate in the bounded inventory.
- Both runners failed to find `Foundation/Foundation.h` and could not resolve `-framework Foundation`.

Before attempting to acquire or stage proprietary Apple SDK material, XB7-11 records the official distribution routes and the restrictions in Apple's published agreements. This is a project compliance gate, not legal advice.

## Official distribution information

Apple's Xcode resources page identifies the Mac App Store as the Xcode download route and links to Apple Developer Downloads for command-line tools and older Xcode releases:

- [Xcode resources — Apple Developer](https://developer.apple.com/xcode/resources/)
- [Apple Developer Downloads](https://developer.apple.com/download/)

Apple's command-line tools documentation states that the Command Line Tools for Xcode package contains the macOS SDK and toolchain binaries that ship with Xcode, and that the package is installed on a Mac under `/Library/Developer/CommandLineTools`. It also states that tools such as `xcodebuild` ship with the Xcode app and are not included in the standalone Command Line Tools package:

- [Installing the command-line tools — Apple Developer Documentation](https://developer.apple.com/documentation/xcode/installing-the-command-line-tools/)
- [Xcode command-line tool reference](https://developer.apple.com/documentation/xcode/xcode-command-line-tool-reference)

The Apple Developer resources page says Apple Account sign-in is required to view downloads and that Apple Developer Program membership is not required for those downloads. Download availability does not override the software license terms.

## Published license constraints

The current public [Xcode and Apple SDKs Agreement](https://www.apple.com/legal/sla/docs/xcode.pdf) states:

- Its Important Note says Apple Software is authorized only for execution on an Apple-branded product running macOS (page 1).
- Section 2.2(A) grants the stated internal-use license to install Apple Software on Apple-branded computers owned or controlled by the licensee (page 3).
- Section 2.5 says Apple Software copies may only be made and used as permitted and prohibits separately using Apple SDKs or running Apple Software on non-Apple-branded hardware (page 4).
- Section 2.7 prohibits installing, using, or running Apple Software or Services on non-Apple-branded computers, and prohibits hosting or making them available over a network unless Apple expressly permits it in writing (page 4).

The current [Apple Developer Program License Agreement](https://developer.apple.com/support/terms/apple-developer-program-license-agreement/) also says not to install, use, or run Apple SDKs on non-Apple-branded computers (section 2.6).

These are the published terms reviewed for this project. This document does not interpret exceptions, third-party cloud provider arrangements, or jurisdiction-specific legal questions. If a proposed hosted-Mac or CI arrangement is not clearly covered by the agreement, obtain written authorization or authoritative clarification from Apple and the provider before using it.

## Project policy

Until a compliant environment and authorization path are confirmed:

1. Do not download, copy, cache, extract, or install Apple SDKs or Xcode onto Windows or Linux runners.
2. Do not place Apple SDK artifacts in GitHub repository contents, Actions artifacts, caches, or other shared project storage.
3. Continue only with SDK-free compiler/linker experiments, synthetic Mach-O fixtures, public documentation research, and independent open-source compatibility work.
4. Treat a future Apple-branded Mac test environment as a separate requirement. Confirm that the hardware is owned or controlled as required by the applicable agreement.
5. Do not assume a third-party hosted Mac runner is automatically permitted merely because its guest OS is macOS. Verify the provider arrangement and any required written permission first.

## Decision

The project has not identified an authorized basis to install Apple SDKs on the existing Windows 2025 or Ubuntu 24.04 CI runners. SDK-backed Foundation/application linking remains blocked on those runners.

The next work may continue on SDK-free Windows/WSL2/Darling compatibility boundaries. Actual Xcode or SDK compatibility claims require a separately verified, license-compliant Apple development environment. No Apple SDK or developer tool was downloaded or installed for this stage.
